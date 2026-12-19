#include "window.h"

#include "language.h"

#include "api_dialog.h"
#include "canvas.h"
#include "combo.h"
#include "ui.h"

#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QFormLayout>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QStyle>

using Ui::notify;

namespace {
QIcon dot(const QColor &color)
{
    QPixmap icon(12, 12);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRect(1, 1, 10, 10));
    return QIcon(icon);
}

void setTone(QLabel *label, const char *tone)
{
    if (label->property("tone").toString() == QLatin1String(tone))
        return;
    label->setProperty("tone", QString::fromLatin1(tone));
    label->style()->unpolish(label);
    label->style()->polish(label);
    label->update();
}
}

bool Window::discardChanges()
{
    if (!task_.dirty() && !canvas_->contourHasPoints())
        return true;
    return QMessageBox::question(this, L::tr("Unsaved Annotations"),
        L::tr("Some annotation changes are unsaved. Discard them?"), QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Cancel) == QMessageBox::Discard;
}

void Window::closeEvent(QCloseEvent *event)
{
    if (!discardChanges()) {
        event->ignore();
        return;
    }
    inference_.cancel();
}

void Window::editApi()
{
    ApiDialog dialog(vision_, this);
    dialog.exec();
}

void Window::applyProfile()
{
    if (inference_.preparingContours() && doc().needsInitialContours())
        return;
    const bool restart = !task_.isFolder() && task_.running();
    inference_.cancelDetection();
    if (restart)
        task_.current().state = ReviewTask::State::Idle;
    refresh();
    if (task_.isFolder())
        inference_.queue(image_);
    else if (restart && vision_.configured())
        inference_.retry(image_);
    else if (!askingForConfig_ && task_.state() == ReviewTask::State::Idle)
        run(VisionAction::AutomaticBoxes);
}

void Window::run(VisionAction action)
{
    QString instruction = prompt_->text().trimmed();
    const QString category = action == VisionAction::TargetBoxes ? doc().category() : QString{};
    if (!category.isEmpty()) {
        const auto target = QStringLiteral("Find only instances of the category \"%1\". "
                                           "Use the exact label \"%1\" for each returned box.").arg(category);
        instruction = instruction.isEmpty() ? target : target + QStringLiteral("\nAdditional instruction: ") + instruction;
    }
    if (task_.running() || image_.isNull() || (action == VisionAction::TargetBoxes && instruction.isEmpty()))
        return;
    if (!vision_.configured() && action != VisionAction::AutomaticBoxes) {
        const QScopedValueRollback asking(askingForConfig_, true);
        editApi();
    }
    if (vision_.configured() && !task_.running())
        inference_.run(image_, {action, instruction, category});
}

bool Window::hasTarget() const
{
    return !prompt_->text().trimmed().isEmpty() || !doc().category().isEmpty();
}

void Window::runTargetOrRetry()
{
    if (hasTarget()) {
        run(VisionAction::TargetBoxes);
    } else if (!task_.running() && !image_.isNull() && task_.state() == ReviewTask::State::Failed && vision_.configured()) {
        inference_.retry(image_);
    }
}

void Window::select(int index)
{
    doc().select(index);
    canvas_->setSelection(doc().selected());
    syncSelection();
    syncContour();
}

void Window::syncSelection()
{
    const int selected = doc().selected();
    const QSignalBlocker blocker(list_);
    if (list_->currentRow() != selected)
        list_->setCurrentRow(selected);
    const bool hasSelection = !image_.isNull() && selected >= 0;
    move_->setEnabled(hasSelection);
    rename_->setEnabled(hasSelection);
    remove_->setEnabled(hasSelection);
    approve_->setEnabled(hasSelection && !doc().boxes().at(selected).approved && !doc().boxes().at(selected).label.isEmpty());
}

void Window::syncChoices()
{
    const auto labels = task_.isFolder() ? task_.classes() : doc().categories();
    const QSignalBlocker blocker(suggestions_);
    bool changed = suggestions_->count() != labels.size() + 1;
    for (int index = 0; !changed && index < labels.size(); ++index)
        changed = suggestions_->itemData(index + 1).toString() != labels[index];
    if (changed) {
        suggestions_->clear();
        suggestions_->addItem(QString{}, QString{});
        for (const auto &label : labels)
            suggestions_->addItem(dot(palette_.color(label)), label, label);
    }
    suggestions_->setItemText(0, L::tr("All Classes"));
    suggestions_->setCurrentIndex(qMax(0, suggestions_->findData(doc().category())));
    suggestions_->setVisible(!labels.isEmpty());
}

void Window::syncRun()
{
    const auto state = task_.state();
    const bool open = output_.active();
    QString status;
    const char *tone = "neutral";
    switch (state) {
    case ReviewTask::State::Idle:
        status = vision_.configured() ? L::tr("Detecting…") : L::tr("Waiting for AI Settings");
        tone = vision_.configured() ? "running" : "neutral";
        break;
    case ReviewTask::State::Running:
        status = inference_.preparingContours()
            ? L::tr("Preparing contours with local SAM…") : L::tr("Detecting…");
        tone = "running";
        break;
    case ReviewTask::State::Ready:
    case ReviewTask::State::Empty:
        status = !task_.isFolder() && inference_.action() == VisionAction::Categories
            ? L::tr("Object suggestions complete") : L::tr("Detection Complete");
        tone = "complete";
        break;
    case ReviewTask::State::Failed:
        status = L::tr("Detection Failed");
        tone = "failure";
        break;
    case ReviewTask::State::Manual: status = L::tr("Manual Review"); break;
    case ReviewTask::State::Restored:
        status = L::tr("Annotations Restored");
        tone = "complete";
        break;
    }
    const bool readFailed = !frameError_.isEmpty();
    if (advanceAfterSave_ && doc().isSaved())
        status = L::tr("Preparing the next image…");
    visionStatus_->setText(readFailed ? frameError_.text() : status);
    if (readFailed)
        tone = "failure";
    setTone(visionStatus_, tone);
    visionStatus_->setVisible(open);
    manual_->setVisible(open && task_.waiting() && !image_.isNull());
    const bool retry = state == ReviewTask::State::Failed && (task_.isFolder() || !hasTarget());
    const bool generate = !task_.isFolder() && !image_.isNull() && hasTarget() && !task_.running();
    generate_->setText(readFailed ? L::tr("Reload Image")
                                  : retry ? L::tr("Retry Detection") : L::tr("Generate Boxes"));
    generate_->setVisible(!task_.isFolder() || retry || readFailed);
    generate_->setEnabled(readFailed || (retry && vision_.configured()) || generate);
}

void Window::refresh()
{
    const bool batch = task_.isFolder();
    instructionLabel_->setText(batch ? L::tr("AI Detection") : L::tr("Annotation Prompt"));
    prompt_->setVisible(!batch);
    scan_->setVisible(!batch);
    navigation_->setVisible(batch);
    previous_->setVisible(batch);
    next_->setVisible(batch);
    progress_->setVisible(batch);
    savedProgress_->setVisible(output_.active());
    savedProgress_->setText(L::tr("Saved %1 / %2").arg(task_.savedCount()).arg(task_.count()));
    if (batch) {
        progress_->setText(QStringLiteral("%1 / %2").arg(task_.index() + 1).arg(task_.count()));
    }
    visionErrorButton_->setVisible(!task_.current().error.isEmpty());
    syncChoices();
    syncAnnotations();
    const bool loaded = !image_.isNull();
    scan_->setEnabled(loaded && !task_.running());
    syncRun();
    list_->setEnabled(loaded);
    syncSelection();
    save_->setEnabled(canSave());
    syncContour();
}

void Window::syncAnnotations()
{
    const QSignalBlocker blocker(list_);
    const auto &boxes = doc().boxes();
    while (list_->count() > boxes.size())
        delete list_->takeItem(list_->count() - 1);
    const int selected = doc().selected();
    QVector<QColor> colors;
    colors.reserve(boxes.size());
    for (int i = 0; i < boxes.size(); ++i) {
        const auto &box = boxes[i];
        const auto color = palette_.color(box.label);
        colors.append(color);
        const bool named = !box.label.isEmpty();
        QString row = named ? QStringLiteral("%1  %2  ·  %3").arg(i + 1).arg(
            box.label, box.approved ? L::tr("Confirmed") : L::tr("Pending"))
            : L::tr("%1  ·  Unnamed").arg(i + 1);
        if (task_.contours()) {
            const auto contour = box.contour.isEmpty() ? L::tr("Contour Needed")
                : box.contourApproved ? L::tr("Contour Confirmed") : L::tr("Contour Pending Review");
            row += u'\n' + contour;
        }
        auto *item = list_->item(i);
        if (!item)
            item = new QListWidgetItem(list_);
        if (item->text() != row)
            item->setText(row);
        if (item->data(Qt::UserRole).value<QColor>() != color) {
            item->setIcon(dot(color));
            item->setData(Qt::UserRole, color);
        }
        const bool hidden = !doc().visible(i);
        if (item->isHidden() != hidden)
            item->setHidden(hidden);
    }
    const auto &category = doc().category();
    canvas_->setBoxes(boxes, colors, category, selected, palette_.color(category));
    const auto review = doc().review();
    count_->setText(review.pending ? L::tr("%1 Pending").arg(review.pending) : QString::number(review.total));
    const bool loaded = !image_.isNull();
    const bool empty = boxes.isEmpty();
    const bool confirmedEmpty = empty && doc().emptyOk();
    const bool noTargets = task_.state() == ReviewTask::State::Empty
        && (task_.isFolder() || inference_.action() != VisionAction::Categories);
    emptyReview_->setVisible(loaded && empty && (confirmedEmpty || noTargets));
    emptyReview_->setText(confirmedEmpty ? L::tr("Confirmed no targets") : L::tr("No targets detected"));
    setTone(emptyReview_, confirmedEmpty ? "complete" : "neutral");
    if (empty)
        approveAll_->setText(L::tr("Confirm Empty Image"));
    else if (review.named != review.pending)
        approveAll_->setText(L::tr("Confirm Named Boxes"));
    else
        approveAll_->setText(category.isEmpty() ? L::tr("Confirm All") : L::tr("Confirm This Class"));
    approveAll_->setVisible(loaded && (review.named > 0 || (empty && !task_.waiting() && !doc().emptyOk())));
}

QString Window::pickLabel(const QString &title, const QString &initial)
{
    if (task_.isFolder()) {
        QDialog dialog(this);
        dialog.setWindowTitle(title);
        auto *form = new QFormLayout(&dialog);
        auto *choices = new Combo(&dialog);
        choices->setObjectName(QStringLiteral("boxClass"));
        choices->setFixedHeight(suggestions_->height());
        choices->addItems(task_.classes());
        choices->setCurrentIndex(qMax(0, choices->findText(initial)));
        form->addRow(L::tr("Class Name"), choices);
        Ui::onLanguage(&dialog, [form, choices] {
            const auto name = L::tr("Class Name");
            choices->setAccessibleName(name);
            static_cast<QLabel *>(form->labelForField(choices))->setText(name);
        });
        auto *actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        form->addRow(actions);
        connect(actions, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(actions, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        return dialog.exec() == QDialog::Accepted ? choices->currentText() : QString{};
    }
    bool accepted = false;
    const auto label = QInputDialog::getText(this, title, L::tr("Class Name"),
                                            QLineEdit::Normal, initial, &accepted).simplified();
    if (accepted && !isEnglishCategory(label))
        notify(this, QMessageBox::Warning, L::tr("Class Name"), L::tr("Enter an English class name."));
    return accepted && isEnglishCategory(label) ? label : QString{};
}

void Window::editLabel()
{
    const int selected = doc().selected();
    if (selected < 0)
        return;
    const auto revision = doc().boxRevision();
    const auto serial = imageSerial_;
    const auto label = pickLabel(L::tr("Change Class"), doc().boxes()[selected].label);
    if (label.isEmpty() || serial != imageSerial_ || doc().boxRevision() != revision)
        return;
    task_.protect(doc().boxes()[selected].bounds);
    doc().rename(selected, label);
    refresh();
}

void Window::addBox(const QRectF &bounds)
{
    const int selected = doc().selected();
    const QString initial = selected < 0 ? doc().category() : doc().boxes()[selected].label;
    const auto serial = imageSerial_;
    const auto label = pickLabel(L::tr("Add Annotation"), initial);
    if (label.isEmpty() || serial != imageSerial_)
        return;
    task_.protect(bounds);
    doc().add(bounds, label);
    saveEdit();
}
