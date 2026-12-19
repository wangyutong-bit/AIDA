#include "dataset_files.h"

#include "language.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

QByteArray imageFingerprint(const QImage &image)
{
    if (image.isNull())
        return {};
    const auto pixels = image.convertToFormat(QImage::Format_ARGB32);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(pixels.width()) + 'x' + QByteArray::number(pixels.height()) + ':');
    hash.addData(QByteArrayView(reinterpret_cast<const char *>(pixels.constBits()), pixels.sizeInBytes()));
    return hash.result();
}

namespace DatasetFiles {
QString dataPath(const QDir &dir, DatasetFormat format)
{
    return dir.filePath(format == DatasetFormat::Yolo ? QStringLiteral("classes.txt") : QStringLiteral("annotations.json"));
}

QString imageName(const QString &stem) { return QStringLiteral("images/%1.png").arg(stem); }

QString labelName(const QString &stem) { return QStringLiteral("labels/%1.txt").arg(stem); }

QString imageLookupKey(const QString &name)
{
#ifdef Q_OS_WIN
    return name.toCaseFolded();
#else
    return name;
#endif
}

QString collisionStem(const QString &source)
{
    const auto hash = QCryptographicHash::hash(source.toUtf8(), QCryptographicHash::Sha256).toHex().left(12);
    return QFileInfo(source).completeBaseName().left(200) + u'_' + QString::fromLatin1(hash);
}

QString sourceKey(const QString &source)
{
    const auto path = imageLookupKey(QDir::cleanPath(QFileInfo(source).absoluteFilePath()));
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString versionPrefix(const QString &source, const QString &sourceId)
{
    return QFileInfo(source).completeBaseName().left(120) + u'_' + sourceId.left(12);
}

QString versionStem(const QString &source, const QByteArray &pixels)
{
    return versionPrefix(source, sourceKey(source)) + u'_' + QString::fromLatin1(pixels.toHex().left(16));
}

static bool validImageReferences(const QJsonObject &coco)
{
    QSet<qint64> ids;
    QSet<QString> names;
    for (const auto item : coco.value("images").toArray()) {
        const auto image = item.toObject();
        const auto id = image.value("id").toInteger(-1);
        const auto name = imageLookupKey(image.value("file_name").toString());
        if (id < 0 || ids.contains(id) || name.trimmed().isEmpty() || names.contains(name))
            return false;
        ids.insert(id);
        names.insert(name);
    }
    for (const auto item : coco.value("annotations").toArray()) {
        if (!ids.contains(item.toObject().value("image_id").toInteger(-1)))
            return false;
    }
    return true;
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
        if (!catalog.coco.value("images").isArray() || !catalog.coco.value("annotations").isArray() || !categories.isArray()
            || !validImageReferences(catalog.coco)) {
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

bool samePixels(const QImage &a, const QImage &b)
{
    return !a.isNull() && !b.isNull()
        && a.convertToFormat(QImage::Format_ARGB32) == b.convertToFormat(QImage::Format_ARGB32);
}
}
