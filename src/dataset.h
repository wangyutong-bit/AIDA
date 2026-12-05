#pragma once

#include "annotation.h"

#include <QImage>
#include <QStringList>
#include <QVector>

enum class DatasetFormat { Yolo, Coco };

// An export is published as a new directory only after every file is written.
bool exportDataset(const QString &destination, const QString &imageName, const QImage &image,
                   const QVector<Annotation> &boxes, const QStringList &classes,
                   DatasetFormat format, QString *error);

