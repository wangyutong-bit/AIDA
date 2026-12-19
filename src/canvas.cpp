#include "canvas.h"

#include "contour.h"
#include "language.h"
#include "ui.h"

#include <QCursor>
#include <QPainter>

#include <cmath>

std::array<QPointF, 4> Canvas::corners(const QRectF &rect)
{
    return {rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
}

namespace {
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
    setMouseTracking(true);
    Ui::onLanguage(this, [this] {
        setAccessibleName(L::tr("Image Annotation Canvas"));
        update();
    });
}

void Canvas::setImage(const QImage &image, bool showContours)
{
    cancelGesture();
    image_ = image;
    showContours_ = showContours;
    drag_ = Drag::None;
    moveReady_ = false;
    drawReady_ = false;
    preview_ = {};
    fit();
}

void Canvas::setBoxes(const QVector<Annotation> &boxes, const QVector<QColor> &colors,
                      const QString &category, int selected, QColor brush)
{
    if (editingContour() && (selected != selected_ || (selected >= 0 &&
        (selected >= boxes.size() || selected >= boxes_.size() || !inCategory(boxes[selected].label, category)
         || boxes[selected].contour != boxes_.at(selected).contour))))
        cancelGesture();
    if (moveReady_ || drag_ == Drag::Move || drag_ == Drag::Resize) {
        const bool sameBox = selected == selected_ && selected >= 0 && selected < boxes.size()
            && selected < boxes_.size() && boxes[selected].bounds == boxes_.at(selected).bounds
            && inCategory(boxes[selected].label, category);
        if (!sameBox) {
            drag_ = Drag::None;
            moveReady_ = false;
        }
    }
    boxes_ = boxes;
    colors_ = colors;
    category_ = category;
    brush_ = brush;
    selected_ = selected;
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
}

void Canvas::setSelection(int index)
{
    if (index != selected_)
        setBoxes(boxes_, colors_, category_, index, brush_);
}

void Canvas::fit()
{
    zoom_ = 1;
    pan_ = {};
    updateCursor(mapFromGlobal(QCursor::pos()));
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
    int best = -1;
    double bestArea = 0;
    for (int index = int(boxes_.size()) - 1; index >= 0; --index) {
        const auto &bounds = boxes_.at(index).bounds;
        if (!visible(index) || (!bounds.contains(point)
            && (!showContours_ || !contourPath(boxes_.at(index).contour).contains(point))))
            continue;
        const double area = bounds.width() * bounds.height();
        if (best < 0 || area < bestArea || (area == bestArea && index == selected_)) {
            best = index;
            bestArea = area;
        }
    }
    return best;
}

bool Canvas::visible(int index) const
{
    return index >= 0 && index < boxes_.size() && inCategory(boxes_.at(index).label, category_);
}

void Canvas::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);
    if (image_.isNull()) {
        painter.setRenderHint(QPainter::Antialiasing);
        const QPointF center = rect().center();
        const QRectF frame(center.x() - 25, center.y() - 49, 50, 38);
        painter.setPen(QPen(QColor("#747a94"), 1.5));
        painter.drawRect(frame);
        painter.setBrush(Qt::white);
        for (const QPointF &corner : corners(frame))
            painter.drawRect(QRectF(corner - QPointF(2.5, 2.5), QSizeF(5, 5)));

        auto heading = font();
        heading.setWeight(QFont::DemiBold);
        painter.setFont(heading);
        const auto textHeight = painter.fontMetrics().height();
        painter.setPen(QColor("#202133"));
        painter.drawText(QRectF(0, center.y() + 6, width(), textHeight), Qt::AlignCenter,
                         L::tr("Open an image to start annotating"));
        return;
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto imageRect = screenRect(QRectF(QPointF(), QSizeF(image_.size())));
    painter.drawImage(imageRect, image_);
    painter.setPen(QColor("#c9ceda"));
    painter.drawRect(imageRect);
    if (showContours_)
        paintContours(painter);

    for (int i = 0; i < boxes_.size(); ++i) {
        if (!visible(i))
            continue;
        const Annotation &box = boxes_.at(i);
        const bool current = i == selected_;
        const bool editing = current && (drag_ == Drag::Move || drag_ == Drag::Resize);
        const QRectF outline = screenRect(editing ? preview_ : box.bounds);
        const QColor color = colors_.at(i);
        QColor fill(color);
        fill.setAlpha(current ? 36 : 14);
        painter.setBrush(fill);
        painter.setPen(QPen(color, current ? 2.5 : 1.8, box.approved ? Qt::SolidLine : Qt::DashLine));
        painter.drawRect(outline);

        const QString label = box.label.isEmpty() ? QString::number(i + 1)
                                                   : QStringLiteral("%1  %2").arg(i + 1).arg(box.label);
        const int nameWidth = qMin(width(), painter.fontMetrics().horizontalAdvance(label) + 14);
        const QRectF tag(qBound(0.0, outline.left(), double(width() - nameWidth)),
                         qMax(0.0, outline.top() - 21), nameWidth, 21);
        painter.fillRect(tag, color);
        painter.setPen(ink(color));
        painter.drawText(tag.adjusted(6, 0, -6, 0), Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(label, Qt::ElideRight, nameWidth - 12));
        if (current && drag_ != Drag::Draw && !moveReady_ && !drawReady_ && !editingContour()) {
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
