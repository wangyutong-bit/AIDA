#include "window.h"

#include "canvas.h"
#include "combo.h"
#include "language.h"
#include "ui.h"

#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

void Window::setupContour(QWidget *panel)
{
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    auto *edit = new QHBoxLayout;
    drawContour_ = Ui::button({}, edit, "drawContour");
    generateContour_ = Ui::button({}, edit, "generateContour");
    cancelContour_ = Ui::button({}, edit, "cancelContour");
    layout->addLayout(edit);
    auto *review = new QHBoxLayout;
    approveContour_ = Ui::button({}, review, "approveContour");
    auto *exportMenu = new MenuButton(QString{}, panel);
    exportMenu->setFixedHeight(32);
    exportContour_ = exportMenu;
    exportContour_->setObjectName(QStringLiteral("exportContours"));
    review->addWidget(exportMenu);
    layout->addLayout(review);
    auto *yolo = exportMenu->menu()->addAction(QStringLiteral("YOLO Segmentation"));
    auto *coco = exportMenu->menu()->addAction(QStringLiteral("COCO Instance Segmentation"));
    yolo->setObjectName(QStringLiteral("exportYoloSegmentation"));
    coco->setObjectName(QStringLiteral("exportCocoSegmentation"));
    contourStatus_ = Ui::text({}, "contourStatus");
    contourStatus_->setTextFormat(Qt::PlainText);
    contourStatus_->setWordWrap(true);
    contourStatus_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(contourStatus_);
    Ui::onLanguage(panel, [this] {
        generateContour_->setText(L::tr("Generate Contour"));
        generateContour_->setToolTip(L::tr("Generate a contour for the selected box with local SAM."));
        approveContour_->setText(L::tr("Confirm Contour"));
        cancelContour_->setText(L::tr("Cancel Drawing"));
        cancelContour_->setToolTip(L::tr("Cancel this outline (Esc)."));
        exportContour_->setText(L::tr("Export Segmentation"));
        syncContour();
    });
    connect(drawContour_, &QPushButton::clicked, this, [this] {
        if (canvas_->drawingContour())
            canvas_->finishContour();
        else
            canvas_->armContour();
    });
    connect(generateContour_, &QPushButton::clicked, this, &Window::generateContour);
    connect(cancelContour_, &QPushButton::clicked, canvas_, &Canvas::cancelGesture);
    connect(approveContour_, &QPushButton::clicked, this, [this] {
        invalidateContour(doc().selected());
        doc().approveContour();
        refresh();
    });
    connect(canvas_, &Canvas::contourEditStarted, this, [this](int index) {
        advanceAfterSave_ = false;
        if (task_.waiting() && (!canvas_->drawingContour() || canvas_->contourHasPoints()))
            manual();
        invalidateContour(index);
        syncContour();
    });
    connect(canvas_, &Canvas::contourChanged, this, &Window::changeContour);
    connect(canvas_, &Canvas::contourMessage, this, [this](const QString &message) {
        contourStatus_->setText(message);
        syncContour();
    });
    connect(yolo, &QAction::triggered, this, [this] { exportContours(DatasetFormat::Yolo); });
    connect(coco, &QAction::triggered, this, [this] { exportContours(DatasetFormat::Coco); });
}

void Window::syncContour()
{
    const bool loaded = !image_.isNull();
    contourTools_->setVisible(loaded && task_.contours());
    canvas_->setToolTip(task_.contours()
        ? L::tr("Drag a vertex to refine the contour. Ctrl+click an edge to insert a vertex. Right-click a vertex to delete it.")
        : QString{});
    if (task_.isFolder()) {
        previous_->setEnabled(task_.canStep(-1, vision_.configured(), canvas_->editingContour(), !frameError_.isEmpty()));
        next_->setEnabled(canAdvance());
    }
    if (!loaded || !task_.contours())
        return;
    const int index = doc().selected();
    const auto *box = loaded && doc().visible(index) ? &doc().boxes()[index] : nullptr;
    const bool editing = canvas_->editingContour();
    auto *menu = exportContour_->menu();
    const auto actions = menu->actions();
    const bool yoloFirst = actions.front()->objectName() == QStringLiteral("exportYoloSegmentation");
    if (yoloFirst != (output_.format() == DatasetFormat::Yolo)) {
        menu->removeAction(actions.back());
        menu->insertAction(actions.front(), actions.back());
    }
    contourStatus_->setVisible(!contourStatus_->text().isEmpty());
    const bool drawing = canvas_->drawingContour();
    cancelContour_->setVisible(drawing);
    generateContour_->setVisible(!drawing);
    drawContour_->setText(drawing ? L::tr("Finish Contour") : L::tr("Draw Contour"));
    drawContour_->setToolTip(drawing ? QString{} : L::tr("Draw for the selected instance, or start on blank canvas to add an instance."));
    drawContour_->setEnabled(loaded && (!editing || drawing));
    generateContour_->setEnabled(box && !inference_.segmenting() && !editing);
    approveContour_->setEnabled(box && !box->label.isEmpty() && !box->contour.isEmpty() && !box->contourApproved && !editing);
    exportContour_->setEnabled(loaded && !exportJob_.active() && !editing);
}

void Window::invalidateContour(int index)
{
    if (inference_.invalidateContour(index))
        contourStatus_->clear();
}

void Window::generateContour()
{
    const int index = doc().selected();
    if (!task_.contours() || !doc().visible(index) || image_.isNull() || inference_.segmenting() || canvas_->editingContour())
        return;
    if (task_.waiting())
        manual();
    inference_.generateContour(image_, index);
    contourStatus_->setText(L::tr("Generating contour for instance %1…").arg(index + 1));
    syncContour();
}

void Window::changeContour(int index, const QList<QPolygonF> &rings)
{
    if (rings.isEmpty())
        return;
    if (task_.waiting())
        manual();
    if (index < 0) {
        const QRectF bounds = rings.front().boundingRect();
        const auto serial = imageSerial_;
        const auto label = task_.isFolder() && task_.classes().size() == 1
            ? task_.classes().front() : pickLabel(L::tr("Add Annotation"), doc().category());
        if (serial != imageSerial_)
            return;
        if (label.isEmpty()) {
            contourStatus_->setText(L::tr("Choose a class to keep this contour. The draft is still open."));
            syncContour();
            canvas_->setFocus();
            return;
        }
        task_.protect(bounds);
        doc().add(bounds, label);
        index = int(doc().boxes().size()) - 1;
        if (!doc().visible(index))
            doc().filter({});
        doc().select(index);
    }
    if (canvas_->drawingContour())
        canvas_->cancelGesture();
    doc().setContour(index, rings);
    refresh();
    canvas_->setFocus();
}

void Window::exportContours(DatasetFormat format)
{
    if (!task_.contours() || exportJob_.active() || canvas_->editingContour())
        return;
    if (task_.dirty()) {
        Ui::notify(this, QMessageBox::Information, L::tr("Export Segmentation"),
                   L::tr("Save your changes with Ctrl+S before exporting."));
        return;
    }
    auto plan = task_.planExport(format, output_.classes());
    if (!confirmSkipped(plan.unsupported, plan.hasContours))
        return;
    if (plan.images.isEmpty()) {
        Ui::notify(this, QMessageBox::Information, L::tr("Export Segmentation"), L::tr("No saved, confirmed contours to export."));
        return;
    }
    const QDir parent(output_.directory());
    const auto base = format == DatasetFormat::Yolo ? QStringLiteral("yolo-segmentation") : QStringLiteral("coco-segmentation");
    auto destination = parent.filePath(base);
    for (int suffix = 2; QFileInfo::exists(destination); ++suffix)
        destination = parent.filePath(base + u'-' + QString::number(suffix));
    exportJob_.start([destination, plan = std::move(plan), format](const std::atomic_bool &stop) {
        QString error;
        exportSegmentation(destination, plan.images, plan.classes, format, &error, &stop);
        return error;
    }, [this, destination](const QString &error) {
        syncContour();
        Ui::notify(this, error.isEmpty() ? QMessageBox::Information : QMessageBox::Warning,
            L::tr("Export Segmentation"), error.isEmpty() ? L::tr("Saved to %1").arg(QDir::toNativeSeparators(destination)) : error);
    });
    syncContour();
}
