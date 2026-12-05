#include "window.h"

#include "canvas.h"

#include <QApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QtConcurrentRun>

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
    requestedCategory_.clear();
    visionError_.clear();
    visionDetails_.clear();
    visionErrorButton_->hide();
    draw_->setChecked(false);
    canvas_->setImage(image_);
    fileInfo_->setText(QFileInfo(path).fileName());
    fileInfo_->setToolTip(path);
    fileInfo_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    refresh();
}

void Window::showFrame()
{
    const auto &path = folder_.current().path;
    showImage(path, readImage(path));
    queueFolder();
}

void Window::queueFolder()
{
    if (!vision_.configured())
        return;
    const int wanted = folder_.wanted();
    if (wanted == folder_.job())
        return;
    cancelJob();
    if (wanted < 0)
        return;

    const auto path = folder_.start(wanted);
    const auto visible = wanted == folder_.index() ? image_ : QImage{};
    // Decode and encode off the UI thread. Stale preparations cannot send a request.
    auto *watcher = new QFutureWatcher<VisionInput>(this);
    prepare_ = watcher;
    connect(watcher, &QFutureWatcher<VisionInput>::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (prepare_ != watcher)
            return;
        prepare_ = nullptr;
        const auto input = watcher->result();
        if (input.size.isEmpty()) {
            const bool current = folder_.job() == folder_.index();
            folder_.fail(QStringLiteral("无法读取图片。"), {});
            folderDone(current);
        } else {
            vision_.detectAllowed(input, folder_.classes());
        }
    });
    watcher->setFuture(QtConcurrent::run([path, visible] {
        return VisionClient::prepare(visible.isNull() ? readImage(path) : visible);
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
    if (!vision_.configured())
        editApi();
    if (!vision_.configured())
        return;
    folder_.retry();
    if (image_.isNull()) {
        showFrame();
    } else {
        refresh();
        queueFolder();
    }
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
    if (key->key() == Qt::Key_Escape && draw_->isChecked()) {
        draw_->setChecked(false);
        return true;
    }
    if (folder_.active() && key->modifiers() == Qt::NoModifier && !qobject_cast<const QLineEdit *>(widget)) {
        if (key->key() == Qt::Key_Left || key->key() == Qt::Key_Right) {
            stepImage(key->key() == Qt::Key_Left ? -1 : 1);
            return true;
        }
    }
    return QMainWindow::eventFilter(object, event);
}
