#include "inference.h"

#include "segmentation.h"

namespace {
struct PreparedFrame {
    QByteArray pixels;
    VisionInput input;
    QImage original;
};

struct PreparedContours {
    QVector<Annotation> boxes;
    QString warning;
};

QString manualHint()
{
    return L::tr("Draw a contour by hand, or press W to draw a box for local SAM.");
}
}

Inference::Inference(ReviewTask &task, VisionClient &client) : task_(task), client_(client)
{
    connect(&client_, &VisionClient::suggestionsReady, this, [this](const QStringList &labels) {
        if (task_.isFolder() || !task_.running())
            return;
        original_ = {};
        task_.suggest(labels);
        emit finished(true);
    });
    connect(&client_, &VisionClient::boxesReady, this, [this](const QVector<Annotation> &boxes) {
        if (!task_.running())
            return;
        if (task_.contours() && !boxes.isEmpty())
            prepareContours(boxes);
        else
            complete(boxes);
    });
    connect(&client_, &VisionClient::failed, this, &Inference::fail);
}

Inference::~Inference()
{
    cancel();
}

void Inference::run(const QImage &image, Request request)
{
    Q_ASSERT(!task_.isFolder() && !task_.running());
    task_.current().edits.clear();
    request_ = std::move(request);
    retry(image);
}

void Inference::retry(const QImage &image)
{
    if (task_.state() == ReviewTask::State::Failed)
        task_.current().edits.clear();
    task_.start(task_.index());
    if (task_.contours())
        original_ = image;
    emit activityChanged();
    switch (request_.action) {
    case Action::Categories:
        client_.suggest(image);
        break;
    case Action::TargetBoxes:
        client_.detect(image, request_.instruction);
        break;
    case Action::AutomaticBoxes:
        client_.detect(image, QStringLiteral(
            "Find the prominent, clearly visible objects in this image. Return up to 20 instance boxes."));
        break;
    }
}

void Inference::queue(const QImage &image)
{
    const int wanted = task_.wanted(!image.isNull(), client_.configured());
    if (wanted == task_.job())
        return;
    cancelDetection();
    if (wanted < 0)
        return;

    request_ = {};
    const bool local = task_.needsInitialContours(wanted);
    const auto path = task_.start(wanted);
    const auto visible = task_.processingCurrent() ? image : QImage{};
    if (local && !visible.isNull()) {
        original_ = visible;
        prepareContours(task_.jobFrame().session.boxes());
        return;
    }
    const auto knownPixels = visible.isNull() ? QByteArray{} : task_.jobFrame().pixels;
    prepare_.start([path, visible, knownPixels, contours = task_.contours(), local](const std::atomic_bool &stop) {
        const auto source = visible.isNull() ? readImage(path) : visible;
        if (stop.load())
            return PreparedFrame{};
        return PreparedFrame{knownPixels.isEmpty() ? imageFingerprint(source) : knownPixels,
                             local ? VisionInput{} : VisionClient::prepare(source),
                             contours ? source : QImage{}};
    }, [this, local](const PreparedFrame &frame) {
        auto &target = task_.jobFrame();
        const bool changed = !target.pixels.isEmpty() && target.pixels != frame.pixels;
        if (changed && task_.processingCurrent()) {
            // The user reached this frame while its older file was still being decoded.
            // Discard it and let the scheduler prepare the now visible image.
            cancelDetection();
            emit finished(true);
            return;
        }
        if (changed || (local ? frame.original.isNull() : frame.input.size.isEmpty())) {
            fail({QT_TRANSLATE_NOOP("L", "Could not read the image."), {}}, {});
            return;
        }
        target.pixels = frame.pixels;
        original_ = frame.original;
        if (local)
            prepareContours(target.session.boxes());
        else
            client_.detectAllowed(frame.input, task_.classes());
    });
}

void Inference::prepareContours(const QVector<Annotation> &boxes)
{
    pending_ = boxes;
    contours_.start([image = std::exchange(original_, {}), directory = segmentationModelDirectory(),
                     predictions = boxes](const std::atomic_bool &stop) mutable {
        PreparedContours result{std::move(predictions), {}};
        for (auto &box : result.boxes) {
            if (stop.load())
                break;
            auto segment = segmentInstance(image, box.bounds, directory);
            box.contour = std::move(segment.contour);
            if (result.warning.isEmpty())
                result.warning = std::move(segment.error);
        }
        return result;
    }, [this](const PreparedContours &result) {
        pending_.clear();
        complete(result.boxes, result.warning);
    });
    emit activityChanged();
}

void Inference::complete(const QVector<Annotation> &boxes, const QString &warning)
{
    original_ = {};
    const bool current = task_.processingCurrent();
    task_.jobFrame().contourWarning = task_.contours() && boxes.isEmpty() ? manualHint() : warning;
    task_.complete(boxes, request_.category, request_.action == Action::AutomaticBoxes);
    emit finished(current);
}

void Inference::fail(const Notice &error, const QString &details)
{
    if (!task_.running())
        return;
    original_ = {};
    const bool current = task_.processingCurrent();
    if (task_.contours())
        task_.jobFrame().contourWarning = manualHint();
    task_.fail(error, details);
    emit finished(current);
}

void Inference::cancelDetection()
{
    prepare_.cancel();
    contours_.cancel();
    pending_.clear();
    original_ = {};
    client_.cancel();
    task_.cancel();
}

void Inference::cancel()
{
    invalidateContour();
    cancelDetection();
}

void Inference::manual()
{
    if (!task_.waiting())
        return;
    if (task_.processingCurrent()) {
        auto &frame = task_.current();
        frame.session.merge(pending_, request_.category, true, frame.edits);
        cancelDetection();
    }
    task_.manual();
    emit finished(true);
}

bool Inference::invalidateContour(int index)
{
    if (instance_ < 0 || (index >= 0 && instance_ != index))
        return false;
    selected_.cancel();
    instance_ = -1;
    return true;
}

void Inference::generateContour(const QImage &image, int index)
{
    const auto &doc = task_.current().session;
    if (segmenting() || !doc.visible(index) || image.isNull())
        return;
    instance_ = index;
    const auto bounds = doc.boxes().at(index).bounds;
    selected_.start([image, bounds, directory = segmentationModelDirectory()](const std::atomic_bool &stop) {
        return stop.load() ? SegmentationResult{} : segmentInstance(image, bounds, directory);
    }, [this, index, frame = task_.index(), revision = doc.boxRevision(), bounds](const SegmentationResult &result) {
        instance_ = -1;
        auto &session = task_.current().session;
        const bool valid = frame == task_.index() && session.boxRevision() == revision
            && index < session.boxes().size() && bounds == session.boxes().at(index).bounds;
        if (valid && !result.contour.isEmpty())
            session.setContour(index, result.contour);
        emit contourFinished(valid ? result.error : QString{});
    });
}
