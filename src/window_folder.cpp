#include "window.h"

#include "language.h"

#include "canvas.h"

#include <QApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QtConcurrentRun>

void Window::connectVision()
{
    connect(&vision_, &VisionClient::suggestionsReady, this, [this](const QStringList &labels) {
        if (!busy_ || folder_.active())
            return;
        busy_ = false;
        singleState_ = doc().boxes().isEmpty() ? Folder::State::Empty : Folder::State::Ready;
        doc().suggest(labels);
        refresh();
    });
    connect(&vision_, &VisionClient::boxesReady, this, [this](const QVector<Annotation> &predictions) {
        if (folder_.active()) {
            if (folder_.job() >= 0) {
                const bool current = folder_.job() == folder_.index();
                folder_.complete(predictions);
                folderDone(current);
            }
            return;
        }
        if (!busy_)
            return;
        const bool automatic = visionAction_ == VisionAction::AutomaticBoxes;
        busy_ = false;
        singleState_ = predictions.isEmpty() ? Folder::State::Empty : Folder::State::Ready;
        doc().merge(predictions, requestedCategory_, automatic, singleEdits_);
        refresh();
    });
    connect(&vision_, &VisionClient::failed, this, [this](const Notice &error, const QString &details) {
        if (folder_.active()) {
            if (folder_.job() >= 0) {
                const bool current = folder_.job() == folder_.index();
                folder_.fail(error, details);
                folderDone(current);
            }
            return;
        }
        if (!busy_)
            return;
        busy_ = false;
        singleState_ = Folder::State::Failed;
        visionError_ = error;
        visionDetails_ = details;
        refresh();
    });
}

void Window::stepImage(int offset)
{
    if (folder_.active() && (offset < 0 || canAdvance()) && folder_.step(offset))
        showFrame();
}

void Window::showImage(const QString &path, const QImage &image)
{
    ++imageSerial_;
    imagePath_ = path;
    image_ = image;
    singleEdits_.clear();
    requestedCategory_.clear();
    visionError_ = {};
    visionDetails_.clear();
    visionErrorButton_->hide();
    canvas_->setImage(image_);
    fileInfo_->setText(QFileInfo(path).fileName());
    fileInfo_->setToolTip(path);
    dismissWelcome();
    refresh();
}

void Window::showFrame()
{
    auto &frame = folder_.current();
    const auto path = frame.path;
    auto image = readImage(path);
    const auto pixels = imageFingerprint(image);
    frameError_ = {};
    if (image.isNull()) {
        frameError_ = {QT_TRANSLATE_NOOP("L", "Could not read the image."), {}};
    } else if (!frame.pixels.isEmpty() && frame.pixels != pixels) {
        if (frame.session.dirty()) {
            frameError_ = {QT_TRANSLATE_NOOP("L", "The source image changed. Restore it to continue editing."), {}};
            image = {};
        } else {
            if (folder_.job() == folder_.index())
                cancelJob();
            frame = Folder::Frame{};
            frame.path = path;
        }
    } else if (frame.pixels.isEmpty() && frame.state == Folder::State::Failed) {
        folder_.retry();
    }
    if (!image.isNull())
        frame.pixels = pixels;
    showImage(path, image);
    queueFolder();
}

void Window::queueFolder()
{
    if (!vision_.configured())
        return;
    const int wanted = folder_.wanted(!image_.isNull());
    if (wanted == folder_.job())
        return;
    cancelJob();
    if (wanted < 0)
        return;

    const auto path = folder_.start(wanted);
    const auto visible = wanted == folder_.index() ? image_ : QImage{};
    // Decode and encode off the UI thread. Stale preparations cannot send a request.
    auto *watcher = new QFutureWatcher<PreparedFrame>(this);
    prepare_ = watcher;
    connect(watcher, &QFutureWatcher<PreparedFrame>::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (prepare_ != watcher)
            return;
        prepare_ = nullptr;
        const auto prepared = watcher->result();
        auto &frame = folder_.jobFrame();
        const bool current = folder_.job() == folder_.index();
        if (!frame.pixels.isEmpty() && frame.pixels != prepared.pixels) {
            if (current) {
                cancelJob();
                queueFolder();
            } else {
                folder_.fail({}, {});
            }
        } else if (prepared.input.size.isEmpty()) {
            folder_.fail({QT_TRANSLATE_NOOP("L", "Could not read the image."), {}}, {});
            folderDone(current);
        } else {
            frame.pixels = prepared.pixels;
            vision_.detectAllowed(prepared.input, folder_.classes());
        }
    });
    watcher->setFuture(QtConcurrent::run([path, visible] {
        const auto image = visible.isNull() ? readImage(path) : visible;
        return PreparedFrame{imageFingerprint(image), VisionClient::prepare(image)};
    }));
}

void Window::cancelJob()
{
    // VisionClient::cancel detaches the old reply before aborting it.
    prepare_ = nullptr;
    vision_.cancel();
    folder_.cancel();
    busy_ = false;
}

void Window::folderDone(bool current)
{
    if (current)
        refresh();
    queueFolder();
}

void Window::retryImage()
{
    if (!frameError_.isEmpty()) {
        showFrame();
        return;
    }
    if (!vision_.configured())
        editApi();
    if (!vision_.configured())
        return;
    folder_.retry();
    refresh();
    queueFolder();
}

void Window::manual()
{
    if (!waiting())
        return;
    if (folder_.active()) {
        if (folder_.job() == folder_.index())
            cancelJob();
        folder_.manual();
        folderDone(true);
    } else {
        cancelJob();
        singleState_ = Folder::State::Manual;
        refresh();
    }
}

bool Window::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() != QEvent::KeyPress)
        return QMainWindow::eventFilter(object, event);
    const auto *widget = qobject_cast<QWidget *>(object);
    if (!widget || widget->window() != this || QApplication::activeModalWidget() || QApplication::activePopupWidget())
        return QMainWindow::eventFilter(object, event);

    const auto *key = static_cast<QKeyEvent *>(event);
    if (key->key() == Qt::Key_Escape && canvas_->cancelGesture())
        return true;
    if (key->modifiers() == Qt::NoModifier && !qobject_cast<const QLineEdit *>(widget)) {
        if (key->key() == Qt::Key_W && !key->isAutoRepeat() && canvas_->armDrawing())
            return true;
        if (folder_.active() && (key->key() == Qt::Key_Left || key->key() == Qt::Key_Right)) {
            stepImage(key->key() == Qt::Key_Left ? -1 : 1);
            return true;
        }
    }
    return QMainWindow::eventFilter(object, event);
}
