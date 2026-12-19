#pragma once

#include "dataset.h"

#include <QJsonArray>

QByteArray classFile(const QStringList &classes);
bool makeRows(const QImage &image, const QVector<Annotation> &boxes, const QStringList &classes,
              QByteArray &yolo, QJsonArray *objects, const QList<qint64> &ids,
              qint64 imageId, qint64 objectId, QString *error);
bool makeSegmentationRows(const QSize &size, const QVector<Annotation> &boxes, const QStringList &classes,
                          QByteArray &labels, QJsonArray *objects, const QList<qint64> &ids,
                          qint64 imageId, qint64 objectId, QString *error);
