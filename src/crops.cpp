#include "crops.h"

#include <QPainter>

#include <cmath>

Crops::Crops(const QImage &image, const QVector<Annotation> &boxes, int start)
    : next_(start)
{
    constexpr int maxCrops = 36;
    if (image.isNull())
        return;
    for (; next_ < boxes.size() && indices_.size() < maxCrops; ++next_) {
        if (boxes[next_].label.isEmpty())
            indices_.append(next_);
    }
    if (indices_.isEmpty())
        return;

    constexpr int width = 174;
    constexpr int height = 158;
    const int count = int(indices_.size());
    const int columns = int(std::ceil(std::sqrt(double(count))));
    const int rows = (count + columns - 1) / columns;
    sheet_ = QImage(width * columns, height * rows, QImage::Format_RGB32);
    sheet_.fill(QColor("#f2f1f5"));
    QPainter painter(&sheet_);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QFont font = painter.font();
    font.setPixelSize(18);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(Qt::black);
    const QRectF imageBounds(QPointF(), QSizeF(image.size()));
    for (int tile = 0; tile < count; ++tile) {
        const int index = indices_[tile];
        const QRect frame((tile % columns) * width + 5, (tile / columns) * height + 5, width - 10, height - 10);
        painter.fillRect(frame, Qt::white);
        painter.drawText(QRect(frame.left(), frame.top(), frame.width(), 27),
                         Qt::AlignCenter, QString::number(index + 1));

        const QRectF bounds = boxes[index].bounds.intersected(imageBounds);
        const QRectF area = QRectF(frame).adjusted(4, 28, -4, -4);
        if (bounds.isEmpty())
            continue;
        const QSizeF size = bounds.size().scaled(area.size(), Qt::KeepAspectRatio);
        const QRectF target(area.center() - QPointF(size.width() / 2, size.height() / 2), size);
        painter.drawImage(target, image, bounds);
    }
}
