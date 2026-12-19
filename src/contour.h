#pragma once

#include <QImage>
#include <QLineF>
#include <QPainterPath>

double polygonArea(const QPolygonF &ring);
bool validContour(const QList<QPolygonF> &rings, const QSize &size, QList<QLineF> *conflicts = nullptr);
QPainterPath contourPath(const QList<QPolygonF> &rings);
QList<QPolygonF> traceMask(const QImage &mask, const QSize &imageSize);
