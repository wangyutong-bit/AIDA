#include "window_driver.h"

#include "mock_vision.h"
#include "../src/canvas.h"
#include "../src/window.h"

#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QTest>
#include <QTextCursor>
#include <QTimer>

namespace Driver {
void saveKey(Canvas *canvas)
{
    // Make keyboard routing deterministic when a class dialog just closed.
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
    QApplication::setActiveWindow(canvas->window());
    QT_WARNING_POP
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
}

bool fixture(const QString &directory, const QList<int> &images)
{
    if (!QDir().mkpath(directory))
        return false;
    for (const int number : images) {
        QImage image(imageSize, QImage::Format_RGB32);
        image.fill(MockVision::color(number));
        if (!image.save(QDir(directory).filePath(QStringLiteral("%1.png").arg(number))))
            return false;
    }
    return true;
}

void choose(QFileDialog *dialog, const QString &path)
{
    const QFileInfo info(path);
    dialog->setDirectory(info.isDir() ? path : info.absolutePath());
    dialog->selectFile(path);
    static_cast<QDialog *>(dialog)->accept();
}

bool openTask(Window &window, bool batch, const QString &source, const QString &output, const QString &format,
              const QString &labels, CancelAt cancel, bool validate, LegacySource legacy, std::optional<bool> contours)
{
    bool accepted = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (auto *picker = qobject_cast<QFileDialog *>(dialog)) {
            const bool destination = picker->windowTitle() == L::tr("Choose Output Folder");
            if (cancel == (destination ? CancelAt::Output : CancelAt::Input))
                picker->reject();
            else {
                if (destination && format.isEmpty())
                    accepted = true;
                choose(picker, destination ? output : source);
            }
        } else if (auto *message = qobject_cast<QMessageBox *>(dialog);
                   message && message->standardButtons().testFlag(QMessageBox::Yes)
                   && message->windowTitle() == L::tr("Restore Annotations")) {
            const auto answer = legacy == LegacySource::Original ? QMessageBox::Yes
                : legacy == LegacySource::Different ? QMessageBox::No : QMessageBox::Cancel;
            accepted = answer != QMessageBox::Cancel;
            message->button(answer)->click();
        } else if (dialog && !qobject_cast<QProgressDialog *>(dialog)) {
            auto *field = dialog->findChild<QPlainTextEdit *>("folderClasses");
            auto *formats = dialog->findChild<QComboBox *>("outputFormat");
            auto *actions = dialog->findChild<QDialogButtonBox *>();
            auto *mode = dialog->findChild<QComboBox *>("annotationMode");
            if (!formats || !mode || !actions || (batch && !field) || cancel == CancelAt::Setup) {
                accepted = false;
                dialog->reject();
                return;
            }
            auto *ok = actions->button(QDialogButtonBox::Ok);
            if (!format.isEmpty())
                formats->setCurrentText(format);
            if (contours.has_value())
                mode->setCurrentIndex(mode->findData(*contours));
            if (validate) {
                field->setPlainText(QStringLiteral("123\n汽车"));
                ok->click();
                auto *error = dialog->findChild<QLabel *>("folderClassError");
                if (!error || !error->isVisible()) {
                    dialog->reject();
                    return;
                }
            }
            if (batch && field->isVisible()) {
                field->setPlainText(QStringLiteral("car"));
                field->moveCursor(QTextCursor::End);
                QTest::keyClick(field, Qt::Key_Left);
                if (field->textCursor().position() != 2) {
                    dialog->reject();
                    return;
                }
                field->setPlainText(labels);
            }
            ok->click();
            accepted = dialog->result() == QDialog::Accepted;
            if (!accepted)
                dialog->reject();
        }
    });
    timer.start(10);
    auto *open = window.findChild<QAction *>(batch ? "openFolder" : "openImage");
    if (!open)
        return false;
    open->trigger();
    return accepted;
}

QPoint screenPoint(const Canvas &canvas, const QPointF &point)
{
    const auto scale = qMin(double(canvas.width() - 40) / imageSize.width(),
                            double(canvas.height() - 40) / imageSize.height());
    const QPointF origin((canvas.width() - imageSize.width() * scale) / 2,
                         (canvas.height() - imageSize.height() * scale) / 2);
    return (origin + point * scale).toPoint();
}

QAction *action(QMenu *menu, const QString &name)
{
    for (auto *item : menu->actions()) {
        if (item->text() == name)
            return item;
    }
    return nullptr;
}

QMenu *boxMenu(Window &window, Canvas &canvas, const QPoint &point)
{
    QContextMenuEvent event(QContextMenuEvent::Mouse, point, canvas.mapToGlobal(point));
    QApplication::sendEvent(&canvas, &event);
    auto *menu = window.findChild<QMenu *>("boxMenu");
    return menu && menu->isVisible() ? menu : nullptr;
}

bool pickClass(Window &window, const QStringList &classes, const QString &label, const std::function<void()> &activate)
{
    bool valid = false;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *combo = dialog->findChild<QComboBox *>("boxClass");
        QStringList options;
        if (combo) {
            for (int index = 0; index < combo->count(); ++index)
                options.append(combo->itemText(index));
            combo->setCurrentText(label);
        }
        valid = combo && options == classes && combo->currentText() == label;
        if (valid)
            dialog->accept();
        else
            dialog->reject();
    });
    timer.start(75);
    activate();
    return valid;
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QByteArray records(const QDir &dir, const QString &format, const QString &name)
{
    if (format == QStringLiteral("YOLO"))
        return read(dir.filePath(QStringLiteral("labels/%1.txt").arg(name)));
    const auto data = QJsonDocument::fromJson(read(dir.filePath("annotations.json"))).object();
    for (const auto item : data.value("images").toArray()) {
        const auto entry = item.toObject();
        if (entry.value("file_name").toString() != QStringLiteral("images/%1.png").arg(name))
            continue;
        QJsonArray rows;
        for (const auto object : data.value("annotations").toArray()) {
            if (object.toObject().value("image_id") == entry.value("id"))
                rows.append(object);
        }
        return QJsonDocument(rows).toJson(QJsonDocument::Compact);
    }
    return {};
}
}
