#include "glass.h"

#include <QEvent>
#include <QHoverEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionButton>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
QPainterPath rounded(const QRectF &bounds, qreal radius)
{
    QPainterPath path;
    path.addRoundedRect(bounds, radius, radius);
    return path;
}

qreal controlRadius(qreal height)
{
    return qBound(5.0, height / 7, 7.0);
}
}

bool Glass::motionEnabled()
{
#ifdef Q_OS_WIN
    BOOL enabled = FALSE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) && enabled;
#else
    return false;
#endif
}

void Glass::paintWelcomeBackdrop(QPainter &painter, const QRectF &area, QPointF anchor)
{
    painter.fillRect(area, QColor("#fefeff"));
    painter.save();
    painter.setClipRect(area, Qt::IntersectClip);
    painter.translate(anchor - QPointF(72, 9));
    painter.rotate(22);
    painter.scale(1.7, 0.56);
    QRadialGradient mist(QPointF(), 155);
    mist.setColorAt(0, QColor(171, 171, 194, 15));
    mist.setColorAt(0.46, QColor(185, 185, 204, 9));
    mist.setColorAt(1, QColor(207, 207, 222, 0));
    painter.fillRect(QRectF(-155, -155, 310, 310), mist);
    painter.restore();
}

void Glass::paintSurface(QPainter &painter, const QRectF &area, Material material, bool enabled,
                         qreal interaction, QPointF light, const QPointF *backdropAnchor, bool opensUp)
{
    const bool popup = material == Material::Popup;
    const bool tinted = material == Material::Purple && enabled;
    const qreal radius = popup ? 6.0 : controlRadius(area.height());
    const QRectF lens = area.adjusted(1.5, 1.5, -1.5, -1.5);
    const auto outline = rounded(lens, radius);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);

    QColor edge("#d7d8e1");
    if (tinted) {
        painter.fillPath(outline, QColor("#654c98"));
        edge = QColor("#654c98");
    } else if (popup) {
        QLinearGradient fill(lens.topLeft(), lens.bottomLeft());
        fill.setColorAt(opensUp ? 1 : 0, QColor("#f3f3f7"));
        fill.setColorAt(opensUp ? 0 : 1, QColor("#fbfbfd"));
        painter.fillPath(outline, fill);
    } else {
        painter.fillPath(outline, enabled ? QColor("#f7f7fa") : QColor("#eeeff3"));
    }

    if (backdropAnchor) {
        painter.save();
        painter.setClipPath(outline, Qt::IntersectClip);
        paintWelcomeBackdrop(painter, area, *backdropAnchor);
        const auto center = lens.center();
        const auto inner = rounded(lens.adjusted(3, 3, -3, -3), radius - 3);
        painter.setClipPath(outline.subtracted(inner), Qt::IntersectClip);
        // Bend only the rim. The center uses the same coordinates as the welcome background.
        const QPointF bent = center + (*backdropAnchor - center) * 1.3 + QPointF(18, 4);
        paintWelcomeBackdrop(painter, area, bent);
        painter.restore();
        QLinearGradient sheen(lens.topLeft(), lens.bottomLeft());
        sheen.setColorAt(0, QColor(255, 255, 255, 82));
        sheen.setColorAt(1, QColor(203, 204, 215, 20));
        painter.fillPath(outline, sheen);
    }

    if (interaction > 0) {
        QRadialGradient hover(light, lens.height() * 1.8);
        const QColor color = tinted ? QColor(255, 255, 255, qRound(25 * interaction))
                                    : QColor(57, 59, 74, qRound(13 * interaction));
        hover.setColorAt(0, color);
        hover.setColorAt(1, QColor(color.red(), color.green(), color.blue(), 0));
        painter.fillPath(outline, hover);
    }
    if (interaction < 0)
        painter.fillPath(outline, QColor(39, 41, 54, qRound(-17 * interaction)));
    painter.setPen(QPen(edge, 1));
    painter.drawPath(outline);
    painter.restore();
}

Glass::Button::Button(const QString &text, QWidget *parent, Material material)
    : Ui::Button(text, parent), material_(material)
{
    setProperty("glassButton", material == Material::Purple ? "purple" : "clear");
    setAttribute(Qt::WA_Hover);
    connect(&motion_, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        interaction_ = value.toReal();
        update();
    });
    connect(this, &QPushButton::pressed, this, [this] { animateTo(-1); });
    connect(this, &QPushButton::released, this, [this] { animateTo(hovered_ ? 1 : 0, true); });
}

void Glass::Button::sampleWelcomeBackdrop()
{
    sampleWelcome_ = true;
}

void Glass::Button::animateTo(qreal target, bool release)
{
    motion_.stop();
    if (!motionEnabled() || qFuzzyCompare(interaction_, target)) {
        interaction_ = target;
        update();
        return;
    }
    motion_.setStartValue(interaction_);
    motion_.setEndValue(target);
    motion_.setDuration(release ? 145 : target < 0 ? 75 : 115);
    motion_.setEasingCurve(QEasingCurve::OutCubic);
    motion_.start();
}

bool Glass::Button::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::HoverEnter:
        hovered_ = true;
        pointer_ = static_cast<QHoverEvent *>(event)->position();
        if (isEnabled() && !isDown())
            animateTo(1);
        break;
    case QEvent::HoverMove:
        if (isEnabled()) {
            pointer_ = static_cast<QHoverEvent *>(event)->position();
            update();
        }
        break;
    case QEvent::HoverLeave:
        hovered_ = false;
        if (!isDown())
            animateTo(0);
        break;
    case QEvent::Hide:
    case QEvent::EnabledChange:
        motion_.stop();
        hovered_ = false;
        interaction_ = 0;
        break;
    default:
        break;
    }
    return Ui::Button::event(event);
}

void Glass::Button::paintGlass(QPainter &painter) const
{
    const QPointF anchor = QRectF(rect()).center();
    const bool menuOpen = menu() && isDown();
    paintSurface(painter, rect(), material_, isEnabled(), menuOpen ? -1 : interaction_,
                 hovered_ ? pointer_ : anchor, sampleWelcome_ ? &anchor : nullptr);
    if (showsKeyboardFocus())
        Ui::paintFocus(painter, rect(), material_ == Material::Purple);
}

void Glass::Button::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    paintGlass(painter);
    QStyleOptionButton option;
    initStyleOption(&option);
    option.state &= ~(QStyle::State_Sunken | QStyle::State_On | QStyle::State_HasFocus);
    style()->drawControl(QStyle::CE_PushButtonLabel, &option, &painter, this);
}
