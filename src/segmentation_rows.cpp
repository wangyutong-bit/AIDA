#include "dataset_rows.h"

#include "contour.h"
#include "language.h"

#include <QJsonObject>
#include <QPainter>

namespace {
QJsonArray rectJson(const QRectF &rect)
{
    return {rect.x(), rect.y(), rect.width(), rect.height()};
}

QString encodeRuns(const QList<qint64> &runs)
{
    QByteArray encoded;
    for (qsizetype i = 0; i < runs.size(); ++i) {
        qint64 remaining = runs[i] - (i > 2 ? runs[i - 2] : 0);
        bool more;
        do {
            const int chunk = int(remaining & 31);
            remaining >>= 5;
            more = remaining != ((chunk & 16) ? -1 : 0);
            encoded.append(char(48 + chunk + (more ? 32 : 0)));
        } while (more);
    }
    return QString::fromLatin1(encoded);
}

bool rasterMask(const QList<QPolygonF> &rings, const QSize &size, QJsonObject &object)
{
    const auto path = contourPath(rings);
    const QRect region = path.boundingRect().toAlignedRect().intersected(QRect(QPoint{}, size));
    QImage mask(region.size(), QImage::Format_RGB32);
    if (mask.isNull())
        return false;
    mask.fill(Qt::black);
    {
        QPainter painter(&mask);
        painter.translate(-region.topLeft());
        painter.fillPath(path, Qt::white);
    }
    // COCO RLE starts with a background run and scans down each column.
    QList<qint64> runs;
    qint64 end = 0;
    qint64 start = 0;
    qint64 area = 0;
    QRect bounds;
    for (int x = region.left(); x <= region.right(); ++x) {
        for (int y = region.top(); y <= region.bottom(); ++y) {
            const auto *row = reinterpret_cast<const QRgb *>(mask.constScanLine(y - region.top()));
            if (!qRed(row[x - region.left()]))
                continue;
            const qint64 position = qint64(x) * size.height() + y;
            if (position != end || area == 0) {
                if (area)
                    runs.append(end - start);
                runs.append(position - end);
                start = position;
            }
            end = position + 1;
            ++area;
            bounds = bounds.united(QRect(x, y, 1, 1));
        }
    }
    if (!area)
        return false;
    runs.append(end - start);
    if (const auto tail = qint64(size.width()) * size.height() - end)
        runs.append(tail);
    object.insert("segmentation", QJsonObject{{"size", QJsonArray{size.height(), size.width()}}, {"counts", encodeRuns(runs)}});
    object.insert("area", area);
    object.insert("bbox", rectJson(bounds));
    return true;
}
}

bool makeSegmentationRows(const QSize &size, const QVector<Annotation> &boxes, const QStringList &classes,
                          QByteArray &labels, QJsonArray *objects, const QList<qint64> &ids,
                          qint64 imageId, qint64 objectId, QString *error)
{
    for (qsizetype index = 0; index < boxes.size(); ++index) {
        const auto &box = boxes[index];
        if (!box.contourApproved)
            continue;
        const auto category = classes.indexOf(box.label);
        if (category < 0 || box.contour.isEmpty() || !validContour(box.contour, size)
            || (!objects && box.contour.size() != 1)) {
            *error = L::tr("Cannot export contour for instance %1 (%2) in this format.").arg(index + 1).arg(box.label);
            return false;
        }
        const auto &ring = box.contour.front();
        if (!objects) {
            labels += QByteArray::number(category);
            for (const auto &p : ring)
                labels += ' ' + QByteArray::number(p.x() / size.width(), 'g', 16)
                    + ' ' + QByteArray::number(p.y() / size.height(), 'g', 16);
            labels += '\n';
            continue;
        }
        QJsonObject object{{"id", objectId++}, {"image_id", imageId},
                           {"category_id", ids.isEmpty() ? category + 1 : ids[category]}, {"iscrowd", 0}};
        if (box.contour.size() == 1) {
            QJsonArray coordinates;
            for (const auto &p : ring) {
                coordinates.append(p.x());
                coordinates.append(p.y());
            }
            QJsonArray polygons;
            polygons.append(coordinates);
            object.insert("segmentation", polygons);
            object.insert("bbox", rectJson(ring.boundingRect()));
            object.insert("area", polygonArea(ring));
        } else if (!rasterMask(box.contour, size, object)) {
            *error = L::tr("Could not rasterize contour for instance %1 (%2).").arg(index + 1).arg(box.label);
            return false;
        }
        objects->append(object);
    }
    return true;
}
