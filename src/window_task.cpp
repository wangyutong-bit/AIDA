#include "window.h"

#include "combo.h"
#include "ui.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <memory>
#include <optional>

namespace {
struct TaskSetup {
    DatasetFormat format;
    QStringList classes;
};

std::optional<TaskSetup> askSetup(QWidget *parent, bool askClasses, const QList<DatasetFormat> &formats)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("标注设置"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *format = new Combo(&dialog);
    format->setObjectName(QStringLiteral("outputFormat"));
    format->setAccessibleName(QStringLiteral("输出格式"));
    for (const auto item : formats)
        format->addItem(item == DatasetFormat::Yolo ? QStringLiteral("YOLO") : QStringLiteral("COCO"));
    format->setEnabled(formats.size() > 1);
    layout->addWidget(new QLabel(QStringLiteral("输出格式"), &dialog));
    layout->addWidget(format);
    auto *label = new QLabel(QStringLiteral("英文类别（每行一个）"), &dialog);
    auto *input = new QPlainTextEdit(&dialog);
    input->setObjectName(QStringLiteral("folderClasses"));
    input->setPlaceholderText(QStringLiteral("person\ncar\ntraffic light"));
    label->setBuddy(input);
    label->setVisible(askClasses);
    input->setVisible(askClasses);
    layout->addWidget(label);
    layout->addWidget(input);
    auto *error = new QLabel(QStringLiteral("请输入至少一个英文类别，每个类别需要包含英文字母。"), &dialog);
    error->setObjectName(QStringLiteral("folderClassError"));
    error->setWordWrap(true);
    error->hide();
    layout->addWidget(error);
    auto *actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    actions->button(QDialogButtonBox::Ok)->setText(QStringLiteral("开始标注"));
    actions->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(actions);
    QStringList classes;
    QObject::connect(actions, &QDialogButtonBox::accepted, &dialog, [&] {
        classes = Folder::parseClasses(input->toPlainText());
        if (askClasses && classes.isEmpty()) {
            error->show();
            input->setFocus();
        } else {
            dialog.accept();
        }
    });
    QObject::connect(actions, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (askClasses)
        input->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return std::nullopt;
    return TaskSetup{formats[format->currentIndex()], classes};
}

struct Resume {
    Output output;
    SavedBoxes boxes;
    QString error;
};

std::optional<Resume> readSaved(QWidget *parent, const QString &directory, DatasetFormat format, const QStringList &paths)
{
    QProgressDialog progress(QStringLiteral("正在读取已保存的标注…"), QStringLiteral("取消"), 0, 0, parent);
    progress.setWindowTitle(QStringLiteral("恢复标注"));
    progress.setWindowModality(Qt::WindowModal);
    auto stop = std::make_shared<std::atomic_bool>(false);
    QFutureWatcher<Resume> watcher;
    QObject::connect(&watcher, &QFutureWatcher<Resume>::finished, &progress, &QDialog::accept);
    QObject::connect(&progress, &QProgressDialog::canceled, &progress, &QDialog::reject);
    watcher.setFuture(QtConcurrent::run([directory, format, paths, stop] {
        Resume result{Output(directory, format, {}), {}, {}};
        result.output.restore(paths, result.boxes, *stop, &result.error);
        return result;
    }));
    if (!watcher.isFinished() && progress.exec() != QDialog::Accepted) {
        stop->store(true);
        return std::nullopt;
    }
    return watcher.result();
}
}

void Window::openTask(bool batch)
{
    const auto last = imagePath_.isEmpty() ? QString{} : QFileInfo(imagePath_).absolutePath();
    const auto source = batch
        ? QFileDialog::getExistingDirectory(this, QStringLiteral("打开文件夹"), last)
        : QFileDialog::getOpenFileName(this, QStringLiteral("打开图片"), last,
            QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.webp);;所有文件 (*)"));
    if (source.isEmpty())
        return;
    const auto paths = batch ? Folder::images(source) : QStringList{source};
    QString error;
    const auto image = batch ? QImage{} : readImage(source, &error);
    if (paths.isEmpty() || (!batch && image.isNull())) {
        Ui::notify(this, QMessageBox::Warning, QStringLiteral("无法打开输入"),
            paths.isEmpty() ? QStringLiteral("文件夹中没有受支持的图片。") : error);
        return;
    }
    const auto destination = QFileDialog::getExistingDirectory(this, QStringLiteral("选择输出文件夹"),
        output_.active() ? output_.directory() : last);
    if (destination.isEmpty())
        return;

    Output output;
    SavedBoxes boxes;
    const auto formats = batch ? Output::existing(destination) : QList<DatasetFormat>{};
    if (formats.isEmpty()) {
        const auto setup = askSetup(this, batch, {DatasetFormat::Yolo, DatasetFormat::Coco});
        if (!setup)
            return;
        output = Output(destination, setup->format, setup->classes);
        if (!output.check(&error)) {
            Ui::notify(this, QMessageBox::Warning, QStringLiteral("无法使用输出文件夹"), error);
            return;
        }
    } else {
        auto format = formats.front();
        if (formats.size() > 1) {
            const auto setup = askSetup(this, false, formats);
            if (!setup)
                return;
            format = setup->format;
        }
        auto resume = readSaved(this, destination, format, paths);
        if (!resume)
            return;
        if (!resume->error.isEmpty()) {
            Ui::notify(this, QMessageBox::Warning, QStringLiteral("无法恢复标注"), resume->error);
            return;
        }
        output = std::move(resume->output);
        boxes = std::move(resume->boxes);
        if (output.classes().isEmpty() && boxes.size() != paths.size()) {
            const auto setup = askSetup(this, true, {format});
            if (!setup)
                return;
            output.setClasses(setup->classes);
        }
    }

    if (!discardChanges())
        return;
    cancelJob();
    single_.reset();
    singleState_ = Folder::State::Idle;
    output_ = std::move(output);
    folder_ = {};
    if (batch) {
        folder_.open(paths, output_.classes(), boxes);
        showFrame();
    } else {
        showImage(source, image);
        prompt_->setFocus();
        run(VisionAction::AutomaticBoxes);
    }
}
