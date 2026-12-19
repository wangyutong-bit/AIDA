#pragma once

#include "annotation.h"

#include <QImage>

struct SegmentationResult {
    QList<QPolygonF> contour;
    QString error;
};

QString segmentationModelDirectory();
SegmentationResult segmentInstance(const QImage &image, const QRectF &bounds, const QString &directory);
