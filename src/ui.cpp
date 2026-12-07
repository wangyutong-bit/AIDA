#include "ui.h"

#include "language.h"

#include <QBoxLayout>
#include <QEvent>
#include <QFocusEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QStyleOptionButton>

namespace {
class LanguageHandler : public QObject {
public:
    LanguageHandler(QWidget *widget, std::function<void()> update)
        : QObject(widget), update_(std::move(update))
    {
        widget->installEventFilter(this);
        update_();
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::LanguageChange)
            update_();
        return false;
    }

private:
    std::function<void()> update_;
};

class FilenameLabel : public QLabel {
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(contentsRect(), Qt::AlignLeft | Qt::AlignVCenter,
                         fontMetrics().elidedText(text(), Qt::ElideMiddle, contentsRect().width()));
    }
};
}

void Ui::KeyboardFocus::handle(const QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        fromKeyboard_ = false;
    } else if (event->type() == QEvent::FocusIn) {
        const auto reason = static_cast<const QFocusEvent *>(event)->reason();
        if (reason != Qt::ActiveWindowFocusReason && reason != Qt::PopupFocusReason)
            fromKeyboard_ = reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason
                || reason == Qt::ShortcutFocusReason;
    }
}

bool Ui::KeyboardFocus::visible(const QWidget &widget) const
{
    return fromKeyboard_ && widget.hasFocus();
}

void Ui::paintFocus(QPainter &painter, const QRectF &area, bool onAccent)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(onAccent ? QColor("#ffffff") : QColor("#635e72"), 1.4));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(area.adjusted(3, 3, -3, -3), 3, 3);
    painter.restore();
}

Ui::Button::Button(const QString &text, QWidget *parent) : QPushButton(text, parent)
{
    setAutoDefault(false);
}

bool Ui::Button::event(QEvent *event)
{
    const bool hadOutline = showsKeyboardFocus();
    focus_.handle(event);
    if (hadOutline != showsKeyboardFocus())
        update();
    return QPushButton::event(event);
}

void Ui::Button::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    QStyleOptionButton option;
    initStyleOption(&option);
    option.state.setFlag(QStyle::State_HasFocus, false);
    style()->drawControl(QStyle::CE_PushButton, &option, &painter, this);
    if (showsKeyboardFocus())
        paintFocus(painter, rect());
}

void Ui::onLanguage(QWidget *widget, std::function<void()> update)
{
    new LanguageHandler(widget, std::move(update));
}

QString Ui::style()
{
    return QString::fromLatin1(R"(
        QWidget { color: #252239; }
        QMainWindow, QDialog { background: #fefeff; }
        QWidget#header { background: #fefeff; border-bottom: 1px solid #e5e6eb; }
        QWidget#inspector { background: #f8f9fb; }
        QWidget#visionPanel { background: #eff0f3; border: 1px solid #e1e3e9; border-radius: 8px; }
        QWidget#navigation {
            background: #f7f7fa; border: 1px solid #d7d8e1; border-radius: 6px;
        }
        QWidget#navigation QPushButton {
            padding: 0 9px; border: 1px solid transparent; border-radius: 4px; background: transparent;
        }
        QWidget#navigation QPushButton:hover { background: #ebedf1; }
        QWidget#navigation QPushButton:pressed { background: #e0e2e8; }
        QWidget#navigation QPushButton:disabled { color: #797487; background: transparent; }
        QFrame#navSeparator { background: #d6d5df; border: none; }
        QLabel { background: transparent; }
        QLabel#section { font-weight: 700; color: #2d2540; }
        QLabel#filename { color: #302940; font-weight: 600; }
        QLabel#imageProgress, QLabel#saveProgress, QLabel#annotationCount,
        QLabel#visionStatus, QLabel#emptyReview { color: #615971; }
        QLabel#visionStatus[tone="running"] { color: #563694; font-weight: 600; }
        QLabel#visionStatus[tone="failure"] { color: #a22843; font-weight: 600; }
        QLabel#visionStatus[tone="complete"] { color: #27604e; font-weight: 600; }
        QLabel#emptyReview[tone="complete"] { color: #27604e; }
        QScrollArea#aiConfigScroll, QWidget#aiConfigViewport, QWidget#aiConfigRows { background: transparent; }
        QFrame#aiProfileRow { background: #ffffff; border: 1px solid #dedfe6; border-radius: 6px; }
        QLabel#aiProfileName { font-weight: 700; }
        QLabel#aiProfileModel { color: #595e72; }
        QLabel#aiProfileActive {
            background: #eff4f0; color: #315946; border-radius: 4px; padding: 5px 8px; font-weight: 600;
        }
        QLabel#aiProfileEmpty { color: #595e72; padding: 10px 0; }
        QLabel#aiConfigError, QLabel#interfaceError { color: #a22843; }
        QLabel#interfaceError { background: #fff6f8; padding: 8px 16px; }
        QScrollArea#aiConfigScroll QScrollBar:vertical { width: 9px; background: #f0f1f5; border: none; }
        QScrollArea#aiConfigScroll QScrollBar::handle:vertical { background: #8a88a1; border-radius: 4px; }
        QScrollArea#aiConfigScroll QScrollBar::add-line:vertical,
        QScrollArea#aiConfigScroll QScrollBar::sub-line:vertical { height: 0; }
        QScrollArea#aiConfigScroll QScrollBar::add-page:vertical,
        QScrollArea#aiConfigScroll QScrollBar::sub-page:vertical { background: none; }
        QPushButton, QLineEdit, QComboBox {
            border: 1px solid #dedfe6; border-radius: 5px;
            background: #ffffff; padding: 7px 10px;
        }
        QPushButton:hover, QComboBox:hover { border-color: #c7c8d3; background: #f4f5f7; }
        QPushButton:pressed { background: #e8e9ee; }
        QPushButton:checked { border-color: #6542b4; background: #f2ecfc; color: #4b3086; }
        QLineEdit:focus { border-color: #8a829b; }
        QLineEdit { placeholder-text-color: #595e72; }
        QPushButton:disabled {
            color: #707488; background: #f0f1f5; border-color: #e4e6ee;
        }
        QPushButton[glassButton] {
            background: transparent; border: 0; padding: 0 13px; color: #302b3e; font-weight: 600;
        }
        QPushButton[glassButton="purple"] { color: #ffffff; font-weight: 700; }
        QPushButton[glassButton]:disabled { color: #797487; }
        QPushButton#suggestObjects { background: transparent; border-color: transparent; color: #514260; }
        QPushButton#suggestObjects:hover { background: #e9e8ee; }
        QPushButton#suggestObjects:disabled { color: #797487; }
        QPushButton#saveImage:enabled { color: #50318e; border-color: #bfb0d7; font-weight: 700; }
        QComboBox[aidaCombo="true"] {
            padding: 6px 32px 6px 15px; background: transparent; border: 0; color: #302b3e; font-weight: 600;
        }
        QComboBox[aidaCombo="true"]::drop-down { width: 29px; border: none; }
        QComboBox[aidaCombo="true"]::down-arrow { image: none; }
        QFrame#comboPopup, QAbstractItemView#choices, QAbstractItemView#choices QWidget {
            border: none; outline: 0; background: transparent;
        }
        QComboBox QAbstractItemView#choices::item {
            padding: 0 28px 0 8px; margin: 0 1px; border-radius: 5px; border: 1px solid transparent;
        }
        QComboBox QAbstractItemView#choices::item:hover { background: #f0f2f7; }
        QComboBox QAbstractItemView#choices::item:selected {
            background: #eae6f3; color: #351b59;
        }
        QComboBox QAbstractItemView#choices::item:focus {
            border-color: #8463ba;
        }
        QAbstractItemView#choices QScrollBar:vertical { width: 8px; border: none; background: #ffffff; }
        QAbstractItemView#choices QScrollBar::handle:vertical { min-height: 22px; border-radius: 4px; background: #858a9e; }
        QAbstractItemView#choices QScrollBar::add-line:vertical, QAbstractItemView#choices QScrollBar::sub-line:vertical { height: 0; }
        QAbstractItemView#choices QScrollBar::add-page:vertical, QAbstractItemView#choices QScrollBar::sub-page:vertical { background: #ffffff; }
        QPushButton[menuButton="true"] { padding-left: 19px; padding-right: 19px; }
        QPushButton[menuButton="true"]::menu-indicator { image: none; width: 0; }
        QListWidget#annotations { padding: 0; outline: 0; background: transparent; border: none; }
        QListWidget#annotations::item { padding: 5px 8px; border: 1px solid transparent; border-radius: 7px; }
        QListWidget#annotations::item:hover { background: #eff0f4; }
        QListWidget#annotations::item:selected { background: #eeebf5; color: #351b59; }
        QListWidget#annotations QScrollBar:vertical {
            width: 10px; margin: 2px 1px; border: none; border-radius: 4px; background: #eef0f6;
        }
        QListWidget#annotations QScrollBar::handle:vertical {
            min-height: 28px; border-radius: 4px; background: #8a88a1;
        }
        QListWidget#annotations QScrollBar::handle:vertical:hover { background: #76569f; }
        QListWidget#annotations QScrollBar::handle:vertical:pressed { background: #6542b4; }
        QListWidget#annotations QScrollBar::add-line:vertical,
        QListWidget#annotations QScrollBar::sub-line:vertical { height: 0; border: none; background: none; }
        QListWidget#annotations QScrollBar::add-page:vertical,
        QListWidget#annotations QScrollBar::sub-page:vertical { background: none; }
        QMenu { padding: 6px; border: 1px solid #cfd3df; border-radius: 6px; background: #ffffff; }
        QMenu[aidaMenu="true"] { padding: 7px; border: none; background: transparent; }
        QMenu::item { padding: 8px 14px; border-radius: 5px; }
        QMenu#openMenu::item { padding: 9px 14px 9px 9px; }
        QMenu#openMenu::icon { position: relative; left: 6px; }
        QMenu#languageOptions::item { padding-right: 30px; }
        QMenu::item:selected { background: #ecedf1; color: #252239; }
        QMenu::item:disabled { color: #707488; }
        QSplitter::handle { background: #dce0e9; }
        QSplitter::handle:hover { background: #a68bcf; }
    )");
}

QWidget *Ui::wordmark(QSize bounds)
{
    auto *logo = new QLabel;
    const QPixmap artwork(QStringLiteral(":/aida/aida-wordmark.png"));
    logo->setAccessibleName(QStringLiteral("AIDA"));
    logo->setObjectName(QStringLiteral("wordmark"));
    logo->setPixmap(artwork);
    logo->setScaledContents(true);
    logo->setFixedSize(artwork.size().scaled(bounds, Qt::KeepAspectRatio));
    return logo;
}

QIcon Ui::openIcon(bool folder)
{
    QPixmap art(36, 36);
    art.setDevicePixelRatio(2);
    art.fill(Qt::transparent);
    QPainter painter(&art);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor("#73569b"), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath outline;
    if (folder) {
        outline.moveTo(2.5, 5.0);
        outline.lineTo(7.0, 5.0);
        outline.lineTo(8.5, 6.5);
        outline.lineTo(15.5, 6.5);
        outline.lineTo(15.5, 13.5);
        outline.lineTo(2.5, 13.5);
        outline.closeSubpath();
    } else {
        painter.drawRoundedRect(QRectF(2.5, 3.5, 13, 11), 2, 2);
        painter.drawPoint(QPointF(11.5, 7.0));
        outline.moveTo(3.5, 12.5);
        outline.lineTo(7.0, 9.0);
        outline.lineTo(9.0, 11.0);
        outline.lineTo(10.5, 9.5);
        outline.lineTo(14.5, 13.5);
    }
    painter.drawPath(outline);
    painter.end();
    return QIcon(art);
}

QPushButton *Ui::button(const QString &title, QBoxLayout *layout, const char *name)
{
    auto *button = new Button(title);
    if (name)
        button->setObjectName(QString::fromLatin1(name));
    layout->addWidget(button);
    return button;
}

QLabel *Ui::text(const QString &value, const char *name)
{
    auto *label = new QLabel(value);
    label->setObjectName(QString::fromLatin1(name));
    label->setTextFormat(Qt::PlainText);
    return label;
}

QLabel *Ui::filename()
{
    auto *label = new FilenameLabel;
    label->setObjectName(QStringLiteral("filename"));
    label->setTextFormat(Qt::PlainText);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}

void Ui::notify(QWidget *parent, QMessageBox::Icon icon, const QString &title,
                const QString &detail, const QString &diagnostic)
{
    QMessageBox dialog(icon, title, {}, QMessageBox::Ok, parent);
    dialog.setTextFormat(Qt::PlainText);
    dialog.setText(detail.isEmpty() ? title : detail);
    if (!diagnostic.isEmpty())
        dialog.setDetailedText(diagnostic);
    dialog.button(QMessageBox::Ok)->setText(L::tr("OK"));
    dialog.exec();
}
