#pragma once

#include "dataset.h"

#include <QDir>
#include <QJsonObject>

namespace DatasetFiles {
struct Catalog {
    QStringList names;
    QList<qint64> ids;
    QJsonObject coco;
    QByteArray previous;
    bool exists = false;
};

QString dataPath(const QDir &dir, DatasetFormat format);
QString imageName(const QString &stem);
QString labelName(const QString &stem);
QString collisionStem(const QString &source);
bool readCatalog(const QDir &dir, DatasetFormat format, Catalog &catalog, QString *error);
bool matchesImage(const QString &path, const QImage &image);
}
