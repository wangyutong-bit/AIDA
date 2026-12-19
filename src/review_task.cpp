#include "review_task.h"

#include <QFileInfo>

#include <algorithm>

void ReviewTask::open(Mode mode, const QStringList &paths, const QStringList &classes,
                      const SavedBoxes &saved, bool contours)
{
    *this = ReviewTask{};
    if (paths.isEmpty())
        return;
    Q_ASSERT(mode == Mode::Folder || paths.size() == 1);
    mode_ = mode;
    frames_.clear();
    classes_ = classes;
    contours_ = contours;
    frames_.reserve(paths.size());
    int firstUnsaved = -1;
    for (const auto &path : paths) {
        Frame frame;
        frame.path = path;
        const auto result = saved.constFind(path);
        if (result != saved.cend()) {
            frame.session.restore(result->boxes, result->contourProject);
            frame.pixels = result->pixels;
            frame.state = State::Restored;
        }
        if (firstUnsaved < 0 && (!frame.session.isSaved() || (contours && frame.session.needsInitialContours()))) {
            firstUnsaved = int(frames_.size());
        }
        frames_.append(std::move(frame));
    }
    index_ = firstUnsaved >= 0 ? firstUnsaved : qMax(0, count() - 1);
}

bool ReviewTask::canSave() const
{
    const auto &doc = current().session;
    const bool draft = contours_ && doc.contourProject() && !doc.boxes().isEmpty();
    return !waiting() && (doc.reviewed() || draft);
}

bool ReviewTask::canStep(int offset, bool detector, bool editing, bool readFailed) const
{
    if (!isFolder() || editing)
        return false;
    if (offset == -1)
        return index_ > 0;
    if (offset != 1 || index_ + 1 >= count())
        return false;
    return (readFailed || (current().session.isSaved() && !waiting()))
        && (!contours_ || !needsWork(index_ + 1, detector));
}

bool ReviewTask::step(int offset, bool detector, bool editing, bool readFailed)
{
    if (!canStep(offset, detector, editing, readFailed))
        return false;
    index_ += offset;
    return true;
}

bool ReviewTask::dirty() const
{
    return std::any_of(frames_.cbegin(), frames_.cend(), [](const Frame &frame) { return frame.session.dirty(); });
}

int ReviewTask::savedCount() const
{
    return int(std::count_if(frames_.cbegin(), frames_.cend(), [](const Frame &frame) { return frame.session.isSaved(); }));
}

void ReviewTask::protect(const QRectF &bounds)
{
    auto &frame = current();
    if (frame.state == State::Idle || frame.state == State::Running || frame.state == State::Failed)
        frame.edits.append(bounds);
}

void ReviewTask::manual()
{
    auto &frame = current();
    frame.state = State::Manual;
    frame.edits.clear();
}

void ReviewTask::retry()
{
    auto &frame = current();
    if (frame.state == State::Failed) {
        frame.error = {};
        frame.details.clear();
        frame.state = State::Idle;
    }
}

bool ReviewTask::needsInitialContours(int index) const
{
    const auto &frame = frames_[index];
    return contours_ && frame.state == State::Restored && frame.session.needsInitialContours();
}

bool ReviewTask::needsWork(int index, bool detector) const
{
    const auto state = frames_[index].state;
    return state == State::Running || (detector && state == State::Idle) || needsInitialContours(index);
}

int ReviewTask::wanted(bool currentReadable, bool detector) const
{
    for (int i = currentReadable ? index_ : index_ + 1; i < count() && i <= index_ + 1; ++i) {
        if (needsWork(i, detector))
            return i;
    }
    return -1;
}

QString ReviewTask::start(int index)
{
    Q_ASSERT(!running() && index >= 0 && index < count());
    job_ = index;
    auto &frame = frames_[index];
    beforeJob_ = frame.state;
    frame.error = {};
    frame.details.clear();
    frame.state = State::Running;
    return frame.path;
}

void ReviewTask::cancel()
{
    if (job_ >= 0) {
        frames_[job_].state = beforeJob_;
        job_ = -1;
    }
}

void ReviewTask::suggest(const QStringList &labels)
{
    auto &frame = frames_[job_];
    frame.session.suggest(labels);
    frame.state = frame.session.boxes().isEmpty() ? State::Empty : State::Ready;
    frame.edits.clear();
    job_ = -1;
}

void ReviewTask::complete(const QVector<Annotation> &boxes, const QString &category, bool automatic)
{
    auto &frame = frames_[job_];
    frame.session.merge(boxes, category, automatic, frame.edits);
    frame.edits.clear();
    frame.state = boxes.isEmpty() ? State::Empty : State::Ready;
    job_ = -1;
}

void ReviewTask::fail(const Notice &error, const QString &details)
{
    auto &frame = frames_[job_];
    frame.state = State::Failed;
    frame.error = error;
    frame.details = details;
    job_ = -1;
}

ReviewTask::ContourExport ReviewTask::planExport(DatasetFormat format, const QStringList &classOrder) const
{
    ContourExport plan{classOrder};
    for (const auto &frame : frames_) {
        const auto &doc = frame.session;
        if (!doc.isSaved())
            continue;
        auto selection = selectContours(doc.boxes(), format);
        for (auto i : selection.unsupported) {
            plan.unsupported.append(L::tr("%1 — instance %2 (%3)").arg(QFileInfo(frame.path).fileName())
                                    .arg(i + 1).arg(doc.boxes().at(i).label));
        }
        if (selection.confirmed.isEmpty() && !doc.emptyOk())
            continue;
        for (auto &box : selection.confirmed) {
            const auto match = std::find_if(plan.classes.cbegin(), plan.classes.cend(), [&box](const QString &label) {
                return sameCategory(label, box.label);
            });
            if (match == plan.classes.cend())
                plan.classes.append(box.label);
            else
                box.label = *match;
        }
        plan.hasContours |= !selection.confirmed.isEmpty();
        plan.images.append({frame.path, std::move(selection.confirmed), frame.pixels});
    }
    return plan;
}
