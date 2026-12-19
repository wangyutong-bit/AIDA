#include "window.h"

#include "language.h"

#include "combo.h"
#include "dataset_files.h"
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

#include <algorithm>
#include <memory>
#include <optional>

namespace {
struct TaskSetup {
    DatasetFormat format;
    QStringList classes;
    bool contours;
};

std::optional<TaskSetup> askSetup(QWidget *parent, bool askClasses, const QList<DatasetFormat> &formats,
                                 const QString &destination, std::optional<bool> fixedMode = {})
{
    QDialog dialog(parent);
    auto *layout = new QVBoxLayout(&dialog);
    auto *format = new Combo(&dialog);
    format->setObjectName(QStringLiteral("outputFormat"));
    for (const auto item : formats)
        format->addItem(item == DatasetFormat::Yolo ? QStringLiteral("YOLO") : QStringLiteral("COCO"));
    format->setEnabled(formats.size() > 1);
    auto *formatLabel = new QLabel(&dialog);
    formatLabel->setBuddy(format);
    layout->addWidget(formatLabel);
    layout->addWidget(format);
    auto *modeLabel = new QLabel(&dialog);
    auto *mode = new Combo(&dialog);
    mode->setObjectName(QStringLiteral("annotationMode"));
    mode->addItem({}, false);
    mode->addItem({}, true);
    mode->setEnabled(!fixedMode.has_value());
    modeLabel->setBuddy(mode);
    layout->addWidget(modeLabel);
    layout->addWidget(mode);

    QList<bool> defaults;
    for (const auto item : formats) {
        const QDir states(DatasetFiles::contourDirectory(QDir(destination), item));
        defaults.append(!states.entryList({QStringLiteral("*.json")}, QDir::Files).isEmpty());
    }
    const auto selectMode = [mode, defaults, fixedMode](int index) {
        mode->setCurrentIndex(fixedMode.value_or(defaults.value(index)) ? 1 : 0);
    };
    selectMode(format->currentIndex());
    QObject::connect(format, &QComboBox::currentIndexChanged, &dialog, selectMode);
    auto *label = new QLabel(&dialog);
    auto *input = new QPlainTextEdit(&dialog);
    input->setObjectName(QStringLiteral("folderClasses"));
    input->setPlaceholderText(QStringLiteral("person\ncar\ntraffic light"));
    label->setBuddy(input);
    label->setVisible(askClasses);
    input->setVisible(askClasses);
    layout->addWidget(label);
    layout->addWidget(input);
    auto *error = new QLabel(&dialog);
    error->setObjectName(QStringLiteral("folderClassError"));
    error->setWordWrap(true);
    error->hide();
    layout->addWidget(error);
    auto *actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(actions);
    Ui::onLanguage(&dialog, [&dialog, formatLabel, format, modeLabel, mode, label, error, actions] {
        dialog.setWindowTitle(L::tr("Annotation Setup"));
        formatLabel->setText(L::tr("Output Format"));
        format->setAccessibleName(formatLabel->text());
        modeLabel->setText(L::tr("Annotation Mode"));
        mode->setAccessibleName(modeLabel->text());
        mode->setItemText(0, L::tr("Object Detection (Boxes)"));
        mode->setItemText(1, L::tr("Instance Segmentation (Contours)"));
        label->setText(L::tr("English Classes (one per line)"));
        error->setText(L::tr("Enter at least one class. Each class must contain an English letter."));
        actions->button(QDialogButtonBox::Ok)->setText(L::tr("Start Annotating"));
        actions->button(QDialogButtonBox::Cancel)->setText(L::tr("Cancel"));
    });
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
    return TaskSetup{formats[format->currentIndex()], classes, mode->currentData().toBool()};
}

struct Resume {
    Output output;
    SavedBoxes boxes;
    QString error;
};

std::optional<Resume> readSaved(QWidget *parent, const QString &directory, DatasetFormat format, const QStringList &paths)
{
    QProgressDialog progress({}, {}, 0, 0, parent);
    Ui::onLanguage(&progress, [&progress] {
        progress.setWindowTitle(L::tr("Restore Annotations"));
        progress.setLabelText(L::tr("Loading saved annotations…"));
        progress.setCancelButtonText(L::tr("Cancel"));
    });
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
    const auto last = task_.current().path.isEmpty() ? QString{} : QFileInfo(task_.current().path).absolutePath();
    const auto folderPicker = QFileDialog::ShowDirsOnly;
    const auto source = batch
        ? QFileDialog::getExistingDirectory(this, L::tr("Open Folder…"), last, folderPicker)
        : QFileDialog::getOpenFileName(this, L::tr("Open Image…"), last,
            L::tr("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All Files (*)"));
    if (source.isEmpty())
        return;
    const auto paths = batch ? Folder::images(source) : QStringList{source};
    QString error;
    const auto image = batch ? QImage{} : readImage(source, &error);
    if (paths.isEmpty() || (!batch && image.isNull())) {
        Ui::notify(this, QMessageBox::Warning, L::tr("Could Not Open Input"),
            paths.isEmpty() ? L::tr("The folder contains no supported images.") : error);
        return;
    }
    const auto destination = QFileDialog::getExistingDirectory(this, L::tr("Choose Output Folder"),
        output_.active() ? output_.directory() : last, folderPicker);
    if (destination.isEmpty())
        return;

    Output output;
    SavedBoxes boxes;
    const auto formats = Output::existing(destination);
    const auto setup = askSetup(this, batch && formats.isEmpty(),
                                formats.isEmpty() ? QList{DatasetFormat::Yolo, DatasetFormat::Coco} : formats,
                                destination);
    if (!setup)
        return;
    const auto format = setup->format;
    if (formats.isEmpty()) {
        output = Output(destination, format, setup->classes);
        if (!output.check(&error)) {
            Ui::notify(this, QMessageBox::Warning, L::tr("Could Not Use Output Folder"), error);
            return;
        }
    } else {
        auto resume = readSaved(this, destination, format, paths);
        if (!resume)
            return;
        if (!resume->error.isEmpty()) {
            Ui::notify(this, QMessageBox::Warning, L::tr("Could Not Restore Annotations"), resume->error);
            return;
        }
        output = std::move(resume->output);
        boxes = std::move(resume->boxes);
        const bool legacy = std::any_of(boxes.cbegin(), boxes.cend(), [](const SavedImage &entry) {
            return entry.needsSourceConfirmation;
        });
        if (legacy) {
            const auto answer = QMessageBox::question(this, L::tr("Restore Annotations"),
                L::tr("Some older exports do not record the original file path. Are these the original source images?"),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::No);
            if (answer == QMessageBox::Cancel)
                return;
            for (auto entry = boxes.begin(); entry != boxes.end();) {
                if (!entry->needsSourceConfirmation) {
                    ++entry;
                } else if (answer == QMessageBox::Yes) {
                    output.associateLegacyImage(entry.key());
                    ++entry;
                } else {
                    entry = boxes.erase(entry);
                }
            }
        }
        if (batch && output.classes().isEmpty()) {
            const auto classes = askSetup(this, true, {format}, destination, setup->contours);
            if (!classes)
                return;
            output.setClasses(classes->classes);
        }
    }

    if (!discardChanges())
        return;
    inference_.cancel();
    output_ = std::move(output);
    frameError_ = {};
    if (batch) {
        task_.open(ReviewTask::Mode::Folder, paths, output_.classes(), boxes, setup->contours);
        showFrame();
    } else {
        output_.allowNewClasses();
        const auto pixels = imageFingerprint(image);
        if (boxes.contains(source) && boxes.value(source).pixels != pixels)
            boxes.remove(source);
        task_.open(ReviewTask::Mode::Single, paths, {}, boxes, setup->contours);
        task_.current().pixels = pixels;
        showImage(source, image);
        prompt_->setFocus();
        if (task_.needsInitialContours(0))
            inference_.queue(image_);
        else if (!doc().wasSaved())
            run(VisionAction::AutomaticBoxes);
    }
}
