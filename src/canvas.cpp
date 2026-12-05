#include "canvas.h"

#include <QContextMenuEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <array>
#include <cmath>

namespace {
std::array<QPointF, 4> corners(const QRectF &rect)
{
    return {rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
}

QColor ink(const QColor &color)
{
    const auto linear = [](double value) {
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    const double light = 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
        + 0.0722 * linear(color.blueF());
    return light > 0.18 ? QColor(Qt::black) : QColor(Qt::white);
}
}

Canvas::Canvas(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(400, 300);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("图像标注画布"));
}

void Canvas::setImage(const QImage &image)
{
    image_ = image;
    drag_ = Drag::None;
    preview_ = {};
    setDrawMode(false);
    fit();
}

void Canvas::setBoxes(const QVector<Annotation> &boxes, const QVector<QColor> &colors,
                      const QString &category, int selected, QColor brush)
{
    if (drag_ == Drag::Move || drag_ == Drag::Resize) {
        const bool sameBox = selected == selected_ && selected >= 0 && selected < boxes.size()
            && selected < boxes_.size() && boxes[selected].bounds == boxes_[selected].bounds;
        if (!sameBox)
            drag_ = Drag::None;
    }
    boxes_ = boxes;
    colors_ = colors;
    category_ = category;
    brush_ = brush;
    selected_ = selected;
    update();
}

void Canvas::setDrawMode(bool active)
{
    drawMode_ = active;
    if (!active && drag_ == Drag::Draw) {
        drag_ = Drag::None;
        preview_ = {};
    }
    setCursor(active ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void Canvas::fit()
{
    zoom_ = 1;
    pan_ = {};
    update();
}

double Canvas::scale() const
{
    if (image_.isNull())
        return 1;
    return zoom_ * qMin(double(width() - 40) / image_.width(), double(height() - 40) / image_.height());
}

QPointF Canvas::origin() const
{
    return QPointF(width() - image_.width() * scale(), height() - image_.height() * scale()) / 2 + pan_;
}

QPointF Canvas::imagePoint(const QPointF &screen) const { return (screen - origin()) / scale(); }

QPointF Canvas::clamp(const QPointF &point) const
{
    return {qBound(0.0, point.x(), double(image_.width())),
            qBound(0.0, point.y(), double(image_.height()))};
}

QRectF Canvas::screenRect(const QRectF &rect) const
{
    return {origin() + rect.topLeft() * scale(), rect.size() * scale()};
}

int Canvas::hit(const QPointF &point) const
{
    if (visible(selected_) && boxes_[selected_].bounds.contains(point))
        return selected_;
    for (int index = int(boxes_.size()) - 1; index >= 0; --index)
        if (visible(index) && boxes_[index].bounds.contains(point))
            return index;
    return -1;
}

bool Canvas::visible(int index) const
{
    return index >= 0 && index < boxes_.size() && inCategory(boxes_[index].label, category_);
}

void Canvas::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor("#eef0f4"));
    if (image_.isNull()) {
        painter.setRenderHint(QPainter::Antialiasing);
        const QPointF center = rect().center();
        const QRectF frame(center.x() - 25, center.y() - 49, 50, 38);
        painter.setPen(QPen(QColor("#747a94"), 1.5));
        painter.drawRect(frame);
        painter.setBrush(QColor("#eef0f4"));
        for (const QPointF &corner : corners(frame))
            painter.drawRect(QRectF(corner - QPointF(2.5, 2.5), QSizeF(5, 5)));

        auto heading = font();
        heading.setWeight(QFont::DemiBold);
        painter.setFont(heading);
        const auto textHeight = painter.fontMetrics().height();
        painter.setPen(QColor("#202133"));
        painter.drawText(QRectF(0, center.y() + 6, width(), textHeight), Qt::AlignCenter,
                         QStringLiteral("打开图片开始标注"));
        return;
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto imageRect = screenRect(QRectF(QPointF(), QSizeF(image_.size())));
    painter.drawImage(imageRect, image_);
    painter.setPen(QColor("#c9ceda"));
    painter.drawRect(imageRect);

    for (int i = 0; i < boxes_.size(); ++i) {
        if (!visible(i))
            continue;
        const Annotation &box = boxes_[i];
        const bool current = i == selected_;
        const bool editing = current && (drag_ == Drag::Move || drag_ == Drag::Resize);
        const QRectF outline = screenRect(editing ? preview_ : box.bounds);
        const QColor color = colors_[i];
        QColor fill(color);
        fill.setAlpha(current ? 36 : 14);
        painter.setBrush(fill);
        painter.setPen(QPen(color, current ? 2.5 : 1.8, box.approved || current ? Qt::SolidLine : Qt::DashLine));
        painter.drawRect(outline);

        const QString label = box.label.isEmpty() ? QString::number(i + 1)
                                                   : QStringLiteral("%1  %2").arg(i + 1).arg(box.label);
        const int nameWidth = qMin(width(), painter.fontMetrics().horizontalAdvance(label) + 12);
        const QRectF tag(qBound(0.0, outline.left(), double(width() - nameWidth)),
                         qMax(0.0, outline.top() - 21), nameWidth, 21);
        painter.fillRect(tag, color);
        painter.setPen(ink(color));
        painter.drawText(tag.adjusted(6, 0, -6, 0), Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(label, Qt::ElideRight, nameWidth - 12));
        if (current && !drawMode_) {
            painter.setPen(QPen(QColor("#142021"), 1));
            painter.setBrush(color);
            for (const QPointF &corner : corners(outline))
                painter.drawRect(QRectF(corner - QPointF(4, 4), QSizeF(8, 8)));
        }
    }
    if (drag_ == Drag::Draw) {
        auto fill = brush_;
        fill.setAlpha(30);
        painter.setBrush(fill);
        painter.setPen(QPen(brush_, 2, Qt::DashLine));
        painter.drawRect(screenRect(preview_));
    }
}

void Canvas::mousePressEvent(QMouseEvent *event)
{
    if (image_.isNull())
        return;
    if (event->button() == Qt::MiddleButton) {
        drag_ = Drag::Pan;
        start_ = event->position() - pan_;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() != Qt::LeftButton || drag_ != Drag::None)
        return;
    setFocus();
    const QPointF point = imagePoint(event->position());
    start_ = point;
    if (drawMode_) {
        if (point != clamp(point))
            return;
        preview_ = QRectF(point, point);
        drag_ = Drag::Draw;
        return;
    }

    if (visible(selected_)) {
        const auto vertices = corners(boxes_[selected_].bounds);
        const auto handles = corners(screenRect(boxes_[selected_].bounds));
        for (int i = 0; i < 4; ++i) {
            if (QLineF(handles[i], event->position()).length() <= 8) {
                anchor_ = vertices[(i + 2) % 4];
                preview_ = source_ = boxes_[selected_].bounds;
                drag_ = Drag::Resize;
                return;
            }
        }
    }

    const int index = hit(point);
    emit selected(index);
    if (index >= 0) {
        preview_ = source_ = boxes_[index].bounds;
        drag_ = Drag::Move;
    }
}

void Canvas::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF point = imagePoint(event->position());
    switch (drag_) {
    case Drag::None:
        return;
    case Drag::Pan:
        pan_ = event->position() - start_;
        break;
    case Drag::Draw:
        preview_ = QRectF(start_, clamp(point)).normalized();
        break;
    case Drag::Resize:
        preview_ = QRectF(anchor_, clamp(point)).normalized();
        break;
    case Drag::Move: {
        const auto moved = source_.translated(point - start_);
        preview_.moveTopLeft({qBound(0.0, moved.left(), image_.width() - source_.width()),
                              qBound(0.0, moved.top(), image_.height() - source_.height())});
        break;
    }
    }
    update();
}

void Canvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (drag_ == Drag::Pan && event->button() == Qt::MiddleButton) {
        drag_ = Drag::None;
        setDrawMode(drawMode_);
        return;
    }
    if (event->button() != Qt::LeftButton || drag_ == Drag::None || drag_ == Drag::Pan)
        return;
    mouseMoveEvent(event);
    const auto completed = drag_;
    drag_ = Drag::None;
    update();
    if (preview_.width() < 1 || preview_.height() < 1)
        return;
    if (completed == Drag::Draw) {
        if (screenRect(preview_).width() >= 4 && screenRect(preview_).height() >= 4)
            emit boxDrawn(preview_);
    } else if (preview_ != source_) {
        emit boxMoved(selected_, preview_);
    }
}

void Canvas::wheelEvent(QWheelEvent *event)
{
    if (image_.isNull() || drag_ != Drag::None)
        return;
    const QPointF anchor = imagePoint(event->position());
    zoom_ = qBound(0.3, zoom_ * std::pow(1.2, event->angleDelta().y() / 120.0), 20.0);
    pan_ += event->position() - (origin() + anchor * scale());
    event->accept();
    update();
}

void Canvas::contextMenuEvent(QContextMenuEvent *event)
{
    const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
    const int index = keyboard ? selected_ : hit(imagePoint(event->pos()));
    if (drag_ != Drag::None || !visible(index)) {
        event->ignore();
        return;
    }
    setFocus(Qt::PopupFocusReason);
    const auto pos = keyboard ? mapToGlobal(screenRect(boxes_[index].bounds).center().toPoint()) : event->globalPos();
    emit editRequested(index, pos);
    event->accept();
}
