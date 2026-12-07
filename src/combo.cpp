#include "combo.h"

#include <QCursor>
#include <QFrame>
#include <QKeyEvent>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QShowEvent>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <utility>

namespace {
void framePopup(QWidget *popup)
{
    popup->setWindowFlags(popup->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    popup->setAttribute(Qt::WA_TranslucentBackground);
}

constexpr int chevronWidth = 8;

void drawChevron(QPainter &painter, QPointF center, bool enabled)
{
    painter.setRenderHint(QPainter::Antialiasing);
    constexpr qreal halfWidth = chevronWidth / 2.0;
    QPainterPath arrow;
    arrow.moveTo(center + QPointF(-halfWidth, -2));
    arrow.lineTo(center + QPointF(0, 2));
    arrow.lineTo(center + QPointF(halfWidth, -2));
    painter.setPen(QPen(enabled ? QColor("#76549c") : QColor("#9a91a4"),
                        1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(arrow);
}

class ChoiceRow : public QStyledItemDelegate {
public:
    ChoiceRow(const QComboBox &combo, QObject *parent) : QStyledItemDelegate(parent), combo_(combo) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        auto size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), 32));
        return size;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        if (index.row() != combo_.currentIndex())
            return;

        const QPointF end(option.rect.right() - 10, option.rect.center().y() - 3);
        QPainterPath mark;
        mark.moveTo(end + QPointF(-9, 3));
        mark.lineTo(end + QPointF(-6, 6));
        mark.lineTo(end);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(QColor("#6542b4"), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPath(mark);
        painter->restore();
    }

private:
    const QComboBox &combo_;
};

class ComboPopup : public QFrame {
public:
    explicit ComboPopup(QWidget *parent) : QFrame(parent, Qt::Popup)
    {
        framePopup(this);
        setObjectName(QStringLiteral("comboPopup"));
        setFrameStyle(QFrame::NoFrame);
    }

    bool opensUp = false;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        Glass::paintSurface(painter, rect(), Glass::Material::Popup, true, 0, {}, nullptr, opensUp);
    }
};

}

DropMenu::DropMenu(QWidget *parent) : QMenu(parent)
{
    framePopup(this);
    setProperty("aidaMenu", true);
    reveal_.setDuration(155);
    reveal_.setEasingCurve(QEasingCurve::OutCubic);
    reveal_.setStartValue(0.0);
    reveal_.setEndValue(1.0);
    connect(&reveal_, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        const qreal progress = value.toReal();
        move(popupTarget_ - QPoint(0, qRound(travel_ * (1 - progress))));
    });
    connect(this, &QMenu::aboutToHide, &reveal_, &QVariantAnimation::stop);
}

void DropMenu::initStyleOption(QStyleOptionMenuItem *option, const QAction *action) const
{
    QMenu::initStyleOption(option, action);
    if (objectName() == QStringLiteral("languageOptions")) {
        option->checkType = QStyleOptionMenuItem::NotCheckable;
        option->checked = false;
        option->menuHasCheckableItems = false;
    }
}

void DropMenu::paintEvent(QPaintEvent *event)
{
    {
        QPainter painter(this);
        Glass::paintSurface(painter, rect(), Glass::Material::Popup, true, 0, {}, nullptr, opensUp_);
    }
    QMenu::paintEvent(event);
    if (objectName() == QStringLiteral("languageOptions")) {
        for (auto *action : actions()) {
            if (!action->isChecked() || !action->isVisible())
                continue;
            const QRect row = actionGeometry(action);
            QPainter painter(this);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor("#615a72"));
            painter.drawEllipse(QPointF(row.right() - 13, QRectF(row).center().y()), 2.8, 2.8);
            break;
        }
    }
}

void DropMenu::showEvent(QShowEvent *event)
{
    QMenu::showEvent(event);
    if (std::exchange(keyboardOpening_, false)) {
        for (auto *action : actions()) {
            if (action->isEnabled() && action->isVisible() && !action->isSeparator()) {
                setActiveAction(action);
                break;
            }
        }
    }
    const auto *button = qobject_cast<const QPushButton *>(parentWidget());
    if (!button || button->menu() != this)
        return;
    const auto screen = button->screen()->availableGeometry();
    if (height() > screen.height() || width() > screen.width())
        return;
    constexpr int gap = 4;
    const auto origin = button->mapToGlobal(QPoint{});
    const int below = origin.y() + button->height() + gap;
    const int above = origin.y() - height() - gap;
    const int aligned = objectName() == QStringLiteral("languageOptions")
        ? origin.x() + button->width() - width() : origin.x();
    const int x = qBound(screen.left(), aligned, screen.right() - width() + 1);
    opensUp_ = below + height() - 1 > screen.bottom() && above >= screen.top();
    const int y = qBound(screen.top(), opensUp_ ? above : below, screen.bottom() - height() + 1);
    popupTarget_ = QPoint(x, y);
    reveal_.stop();
    if (!Glass::motionEnabled()) {
        move(popupTarget_);
        return;
    }
    // A short slide starts on the trigger's near edge and ends at the normal popup position.
    travel_ = opensUp_ ? -gap : gap;
    move(popupTarget_ - QPoint(0, travel_));
    reveal_.start();
}

Combo::Combo(QWidget *parent)
    : QComboBox(parent), panel_(new ComboPopup(this)), list_(new QListView(panel_))
{
    setProperty("aidaCombo", true);
    panel_->installEventFilter(this);
    auto *layout = new QVBoxLayout(panel_);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(list_);
    list_->setObjectName(QStringLiteral("choices"));
    list_->setFrameStyle(QFrame::NoFrame);
    list_->setUniformItemSizes(true);
    list_->setSpacing(2);
    list_->setIconSize(QSize(10, 10));
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list_->setItemDelegate(new ChoiceRow(*this, list_));
    list_->installEventFilter(this);
    setIconSize(QSize(10, 10));
    setMaxVisibleItems(10);
    connect(list_, &QListView::clicked, this, &Combo::choose);
    connect(list_, &QListView::activated, this, &Combo::choose);
}

void Combo::showPopup()
{
    if (!count() || panel_->isVisible())
        return;
    list_->setModel(model());
    list_->setModelColumn(modelColumn());
    list_->setRootIndex(rootModelIndex());
    list_->setAccessibleName(accessibleName());
    list_->setCurrentIndex(model()->index(qMax(0, currentIndex()), modelColumn(), rootModelIndex()));

    constexpr int gap = 4;
    const QRect desktop = screen()->availableGeometry();
    const QPoint start = mapToGlobal(QPoint());
    const int below = start.y() + height() + gap;
    const int roomBelow = desktop.bottom() + 1 - below;
    const int roomAbove = start.y() - gap - desktop.top();
    const int row = qMax(32, list_->sizeHintForRow(0)) + 2 * list_->spacing();
    const int desired = qMin(count(), maxVisibleItems()) * row + 14;
    const bool down = desired <= roomBelow || roomBelow >= roomAbove;
    const int height = qBound(1, desired, qMax(1, down ? roomBelow : roomAbove));
    const int width = qMin(desktop.width(), qMax(this->width(), list_->sizeHintForColumn(modelColumn()) + 28));
    const int left = qBound(desktop.left(), start.x(), desktop.right() + 1 - width);
    static_cast<ComboPopup *>(panel_)->opensUp = !down;
    panel_->setGeometry(left, down ? below : start.y() - gap - height, width, height);
    panel_->show();
    list_->setFocus(Qt::PopupFocusReason);
    list_->scrollTo(list_->currentIndex());
}

void Combo::hidePopup()
{
    if (panel_->isVisible())
        panel_->hide();
    else
        QComboBox::hidePopup();
}

void Combo::choose(const QModelIndex &index)
{
    if (!panel_->isVisible() || !index.isValid() || !index.flags().testFlag(Qt::ItemIsEnabled))
        return;
    const int row = index.row();
    hidePopup();
    setCurrentIndex(row);
    emit activated(row);
    emit textActivated(currentText());
}

bool Combo::eventFilter(QObject *object, QEvent *event)
{
    if (object == panel_ && event->type() == QEvent::Hide) {
        QComboBox::hidePopup();
        update();
    }
    if (object == list_ && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Escape) {
            hidePopup();
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            choose(list_->currentIndex());
            return true;
        }
    }
    return QComboBox::eventFilter(object, event);
}

bool Combo::event(QEvent *event)
{
    const bool hadOutline = focus_.visible(*this);
    focus_.handle(event);
    if (hadOutline != focus_.visible(*this))
        update();
    return QComboBox::event(event);
}

void Combo::paintEvent(QPaintEvent *)
{
    QStylePainter painter(this);
    QStyleOptionComboBox option;
    initStyleOption(&option);
    Glass::paintSurface(painter, rect(), Glass::Material::Clear, isEnabled(), underMouse() ? 0.45 : 0,
                        mapFromGlobal(QCursor::pos()));
    painter.drawControl(QStyle::CE_ComboBoxLabel, option);
    drawChevron(painter, QPointF(width() - 17, height() / 2.0 + 1), isEnabled());
    if (focus_.visible(*this))
        Ui::paintFocus(painter, rect());
}

MenuButton::MenuButton(const QString &text, QWidget *parent) : Glass::Button(text, parent)
{
    setProperty("menuButton", true);
    setMenu(new DropMenu(this));
}

void MenuButton::keyPressEvent(QKeyEvent *event)
{
    const int key = event->key();
    if ((key == Qt::Key_Down || key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)
        && !event->isAutoRepeat()) {
        static_cast<DropMenu *>(menu())->showFromKeyboard();
        event->accept();
        showMenu();
        return;
    }
    Glass::Button::keyPressEvent(event);
}

void MenuButton::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    paintGlass(painter);
    const QString caption = text();
    constexpr int gap = 6;
    const int textWidth = fontMetrics().horizontalAdvance(caption);
    const int left = (width() - textWidth - gap - chevronWidth) / 2;
    style()->drawItemText(&painter, QRect(left, 0, textWidth, height()), Qt::AlignCenter,
                          palette(), isEnabled(), caption, QPalette::ButtonText);
    drawChevron(painter, QPointF(left + textWidth + gap + chevronWidth / 2.0, height() / 2.0 + 1),
                isEnabled());
}
