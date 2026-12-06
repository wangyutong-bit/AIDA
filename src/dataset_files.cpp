#include "dataset_files.h"

#include "language.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace DatasetFiles {
QString dataPath(const QDir &dir, DatasetFormat format)
{
    return dir.filePath(format == DatasetFormat::Yolo ? QStringLiteral("classes.txt") : QStringLiteral("annotations.json"));
}

QString imageName(const QString &stem) { return QStringLiteral("images/%1.png").arg(stem); }

QString labelName(const QString &stem) { return QStringLiteral("labels/%1.txt").arg(stem); }

QString collisionStem(const QString &source)
{
    const auto hash = QCryptographicHash::hash(source.toUtf8(), QCryptographicHash::Sha256).toHex().left(12);
    return QFileInfo(source).completeBaseName().left(200) + u'_' + QString::fromLatin1(hash);
}

bool readCatalog(const QDir &dir, DatasetFormat format, Catalog &catalog, QString *error)
{
    if (!dir.exists()) {
        *error = L::tr("The output folder is unavailable. %1").arg(dir.absolutePath());
        return false;
    }
    QFile file(dataPath(dir, format));
    catalog.exists = file.exists();
    if (!catalog.exists)
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        *error = L::tr("Could not read %1. %2").arg(file.fileName(), file.errorString());
        return false;
    }
    catalog.previous = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        *error = file.errorString();
        return false;
    }
    if (format == DatasetFormat::Yolo) {
        if (!catalog.previous.isEmpty()) {
            auto text = QString::fromUtf8(catalog.previous);
            if (text.endsWith(u'\n'))
                text.chop(1);
            catalog.names = text.split(u'\n');
            for (auto &name : catalog.names)
                name = name.trimmed();
        }
    } else {
        catalog.coco = QJsonDocument::fromJson(catalog.previous).object();
        const auto categories = catalog.coco.value("categories");
        if (!catalog.coco.value("images").isArray() || !catalog.coco.value("annotations").isArray() || !categories.isArray()) {
            *error = L::tr("The existing annotations.json has an invalid format.");
            return false;
        }
        for (const auto value : categories.toArray()) {
            const auto category = value.toObject();
            const auto id = category.value("id").toInteger(-1);
            if (id < 0 || catalog.ids.contains(id)) {
                *error = L::tr("The existing COCO category IDs are invalid or duplicated.");
                return false;
            }
            catalog.ids.append(id);
            catalog.names.append(category.value("name").toString());
        }
    }
    QStringList unique;
    for (const auto &name : catalog.names) {
        if (name.isEmpty() || unique.contains(name, Qt::CaseInsensitive)) {
            *error = L::tr("The output folder contains empty or duplicate class names.");
            return false;
        }
        unique.append(name);
    }
    return true;
}

bool matchesImage(const QString &path, const QImage &image)
{
    return !image.isNull()
        && readImage(path).convertToFormat(QImage::Format_ARGB32) == image.convertToFormat(QImage::Format_ARGB32);
}
}
