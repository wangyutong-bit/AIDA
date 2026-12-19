#include "window.h"

#include "language.h"

#include "canvas.h"
#include "ui.h"

#include <QApplication>
#include <QFileInfo>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

void Window::connectVision()
{
    connect(scan_, &QPushButton::clicked, this, [this] { run(VisionAction::Categories); });
    connect(visionErrorButton_, &QPushButton::clicked, this, [this] {
        Ui::notify(this, QMessageBox::Warning, L::tr("AI Detection"), task_.current().error.text(), task_.current().details);
    });
    connect(generate_, &QPushButton::clicked, this, [this] {
        if (task_.isFolder()) {
            retryImage();
        } else {
            runTargetOrRetry();
        }
    });
    connect(manual_, &QPushButton::clicked, this, &Window::manual);
    connect(prompt_, &QLineEdit::returnPressed, this, [this] {
        if (generate_->isEnabled())
            runTargetOrRetry();
    });
    connect(prompt_, &QLineEdit::textChanged, this, &Window::syncRun);
    connect(&inference_, &Inference::activityChanged, this, &Window::refresh);
    connect(&inference_, &Inference::contourFinished, this, [this](const QString &message) {
        contourStatus_->setText(message);
        refresh();
    });
    connect(&inference_, &Inference::finished, this, [this](bool current) {
        if (current && !canvas_->editingContour())
            contourStatus_->setText(task_.current().contourWarning);
        if (advanceAfterSave_ && canAdvance()) {
            stepImage(1);
            return;
        }
        refresh();
        if (task_.isFolder())
            inference_.queue(image_);
    });
}

void Window::stepImage(int offset)
{
    if (task_.step(offset, vision_.configured(), canvas_->editingContour(), !frameError_.isEmpty()))
        showFrame();
}

void Window::showImage(const QString &path, const QImage &image)
{
    ++imageSerial_;
    advanceAfterSave_ = false;
    invalidateContour();
    contourStatus_->clear();
    image_ = image;
    canvas_->setImage(image_, task_.contours());
    fileInfo_->setText(QFileInfo(path).fileName());
    fileInfo_->setToolTip(path);
    dismissWelcome();
    refresh();
}

void Window::showFrame()
{
    auto &frame = task_.current();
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
            if (task_.job() == task_.index())
                inference_.cancel();
            frame = ReviewTask::Frame{};
            frame.path = path;
        }
    } else if (frame.pixels.isEmpty() && frame.state == ReviewTask::State::Failed) {
        task_.retry();
    }
    if (!image.isNull())
        frame.pixels = pixels;
    showImage(path, image);
    contourStatus_->setText(frame.contourWarning);
    syncContour();
    inference_.queue(image_);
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
    task_.retry();
    refresh();
    inference_.queue(image_);
}

void Window::manual()
{
    inference_.manual();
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
    if (qobject_cast<const QLineEdit *>(widget))
        return QMainWindow::eventFilter(object, event);
    const bool plain = key->modifiers() == Qt::NoModifier;
    const bool keypadEnter = key->key() == Qt::Key_Enter && key->modifiers() == Qt::KeypadModifier;
    if ((plain || keypadEnter) && canvas_->contourKey(key->key()))
        return true;
    if (key->matches(QKeySequence::Undo) && canvas_->contourKey(Qt::Key_Backspace))
        return true;
    if (plain) {
        if (key->key() == Qt::Key_W && !key->isAutoRepeat() && canvas_->armDrawing())
            return true;
        if (task_.isFolder() && (key->key() == Qt::Key_Left || key->key() == Qt::Key_Right)) {
            stepImage(key->key() == Qt::Key_Left ? -1 : 1);
            return true;
        }
    }
    return QMainWindow::eventFilter(object, event);
}
