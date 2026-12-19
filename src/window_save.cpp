#include "window.h"

#include "language.h"
#include "canvas.h"

#include "ui.h"

#include <QPushButton>

bool Window::canAdvance() const
{
    return task_.canStep(1, vision_.configured(), canvas_->editingContour(), !frameError_.isEmpty());
}

bool Window::canSave() const
{
    return output_.active() && !image_.isNull() && task_.canSave();
}

bool Window::confirmSkipped(const QStringList &instances, bool allowSkip)
{
    if (instances.isEmpty())
        return true;
    QMessageBox dialog(QMessageBox::Warning, L::tr("Export Segmentation"),
        L::tr("YOLO cannot preserve holes or separate regions in these instances. Choose COCO to keep their shape."),
        QMessageBox::Cancel, this);
    dialog.setDetailedText(instances.join(u'\n'));
    auto *skip = dialog.addButton(L::tr("Skip These Instances"), QMessageBox::AcceptRole);
    skip->setEnabled(allowSkip);
    dialog.exec();
    return dialog.clickedButton() == skip;
}

bool Window::writeCurrent()
{
    if (!canSave() || (doc().isSaved() && !task_.contours()))
        return false;

    QList<qsizetype> skipped;
    if (task_.contours() && output_.format() == DatasetFormat::Yolo) {
        skipped = selectContours(doc().boxes(), output_.format()).unsupported;
        QStringList instances;
        for (auto i : skipped)
            instances.append(L::tr("Instance %1 (%2)").arg(i + 1).arg(doc().boxes().at(i).label));
        if (!confirmSkipped(instances, true))
            return false;
    }

    QString error;
    const bool saved = task_.contours()
        ? output_.saveContours(task_.current().path, image_, doc().boxes(), skipped, doc().emptyOk(), &error)
        : output_.save(task_.current().path, image_, doc().boxes(), &error, doc().contourProject(), doc().reviewed());
    if (!saved) {
        Ui::notify(this, QMessageBox::Warning, L::tr("Save Failed"), error);
        return false;
    }
    doc().saved();
    return true;
}

void Window::saveCurrent()
{
    advanceAfterSave_ = false;
    if (canvas_->editingContour()) {
        emit canvas_->contourMessage(L::tr("Finish or cancel the current contour edit before saving."));
        return;
    }
    if (!canSave() || ((task_.contours() || !doc().isSaved()) && !writeCurrent()))
        return;
    if (canAdvance())
        stepImage(1);
    else {
        advanceAfterSave_ = task_.contours() && task_.index() + 1 < task_.count();
        refresh();
    }
}

void Window::saveEdit()
{
    if (!task_.contours() && task_.isFolder() && doc().wasSaved())
        writeCurrent();
    refresh();
}
