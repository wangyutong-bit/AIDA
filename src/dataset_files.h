#pragma once

#include "dataset.h"

#include <QDir>
#include <QJsonObject>

namespace DatasetFiles {
bool validInstance(const Annotation &box, const QSize &size);
QString contourDirectory(const QDir &dir, DatasetFormat format);
QString contourFile(const QDir &dir, DatasetFormat format, const QString &source, const QByteArray &pixels);
QByteArray contourState(const QString &source, const QByteArray &pixels, const QString &stem,
                        const QStringList &classes, const QVector<Annotation> &boxes);
struct Catalog {
    QStringList names;
    QList<qint64> ids;
    QJsonObject coco;
    QByteArray previous;
    bool exists = false;
};

QString dataPath(const QDir &dir, DatasetFormat format);
QString imageName(const QString &stem);
QString imageLookupKey(const QString &name);
QString labelName(const QString &stem);
QString collisionStem(const QString &source);
QString versionPrefix(const QString &source, const QString &sourceId);
QString versionStem(const QString &source, const QByteArray &pixels);
QString sourceKey(const QString &source);
inline constexpr auto sourceText = "AIDA.Source";
bool readCatalog(const QDir &dir, DatasetFormat format, Catalog &catalog, QString *error);
bool samePixels(const QImage &a, const QImage &b);
}
