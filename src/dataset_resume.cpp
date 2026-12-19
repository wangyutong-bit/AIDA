#include "dataset_files.h"

#include "language.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace DatasetFiles;

namespace {
struct CocoIndex {
    QHash<QString, QJsonObject> images;
    QHash<qint64, QJsonArray> objects;

    explicit CocoIndex(const QJsonObject &coco)
    {
        for (const auto item : coco.value("images").toArray()) {
            const auto image = item.toObject();
            images.insert(imageLookupKey(image.value("file_name").toString()), image);
        }
        for (const auto item : coco.value("annotations").toArray())
            objects[item.toObject().value("image_id").toInteger(-1)].append(item);
    }
};

bool addBox(QVector<Annotation> &boxes, const QRectF &rect, const QSize &size, const QString &label)
{
    if (!std::isfinite(rect.x()) || !std::isfinite(rect.y()) || !std::isfinite(rect.width())
        || !std::isfinite(rect.height()) || !rect.isValid() || label.isEmpty())
        return false;
    const auto cropped = rect.intersected(QRectF(QPointF{}, QSizeF(size)));
    if (cropped.isEmpty())
        return false;
    boxes.append({cropped, label, true});
    return true;
}

bool readYolo(const QString &path, const QStringList &classes, const QSize &size, QVector<Annotation> &boxes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    while (!file.atEnd()) {
        const auto line = file.readLine().simplified();
        if (line.isEmpty())
            continue;
        const auto fields = line.split(' ');
        if (fields.size() != 5)
            return false;
        bool ok = false;
        const int index = fields[0].toInt(&ok);
        if (!ok || index < 0 || index >= classes.size())
            return false;
        double values[4];
        for (int i = 0; i < 4; ++i) {
            values[i] = fields[i + 1].toDouble(&ok);
            if (!ok || !std::isfinite(values[i]) || values[i] < 0 || values[i] > 1)
                return false;
        }
        const QRectF rect((values[0] - values[2] / 2) * size.width(), (values[1] - values[3] / 2) * size.height(),
                          values[2] * size.width(), values[3] * size.height());
        if (!addBox(boxes, rect, size, classes[index]))
            return false;
    }
    return file.error() == QFileDevice::NoError;
}

bool readCoco(const CocoIndex &index, const QString &name, const Catalog &catalog,
              const QSize &size, QVector<Annotation> &boxes)
{
    const auto image = index.images.value(imageLookupKey(name));
    const auto id = image.value("id").toInteger(-1);
    if (id < 0 || image.value("width").toInt() != size.width() || image.value("height").toInt() != size.height())
        return false;
    for (const auto item : index.objects.value(id)) {
        const auto object = item.toObject();
        const int category = catalog.ids.indexOf(object.value("category_id").toInteger(-1));
        const auto coords = object.value("bbox").toArray();
        if (category < 0 || coords.size() != 4)
            return false;
        const auto nan = std::numeric_limits<double>::quiet_NaN();
        const QRectF rect(coords[0].toDouble(nan), coords[1].toDouble(nan), coords[2].toDouble(nan), coords[3].toDouble(nan));
        if (!addBox(boxes, rect, size, catalog.names[category]))
            return false;
    }
    return true;
}
}

QList<DatasetFormat> Output::existing(const QString &directory)
{
    const QDir dir(directory);
    QList<DatasetFormat> formats;
    for (const auto format : {DatasetFormat::Yolo, DatasetFormat::Coco}) {
        if (QFileInfo::exists(dataPath(dir, format)) ||
            !QDir(contourDirectory(dir, format)).entryList({QStringLiteral("*.json")}, QDir::Files).isEmpty())
            formats.append(format);
    }
    return formats;
}

bool Output::restore(const QStringList &paths, SavedBoxes &saved, const std::atomic_bool &stop, QString *error)
{
    const QDir dir(directory_);
    Catalog catalog;
    if (!readCatalog(dir, format_, catalog, error))
        return false;
    if (classes_.isEmpty())
        classes_ = catalog.names;
    if (!restoreContours(paths, saved, stop, error))
        return false;
    if (!catalog.exists)
        return true;

    const bool yolo = format_ == DatasetFormat::Yolo;
    const CocoIndex coco(catalog.coco);
    QSet<QString> used;
    QSet<QString> copies;
    QSet<QString> versions;
    for (const auto &file : QDir(dir.filePath(QStringLiteral("images"))).entryInfoList({QStringLiteral("*.png")}, QDir::Files)) {
        const auto stem = file.completeBaseName().toCaseFolded();
        copies.insert(stem);
        const auto separator = stem.lastIndexOf(u'_');
        if (separator >= 0 && stem.size() - separator == 17)
            versions.insert(stem.left(separator));
    }
    QHash<QString, QStringList> byStem;
    for (const auto &path : paths)
        byStem[QFileInfo(path).completeBaseName().toCaseFolded()].append(path);
    for (const auto &source : paths) {
        if (stop.load())
            return false;
        if (saved.contains(source))
            continue;
        const auto base = QFileInfo(source).completeBaseName();
        const auto collision = collisionStem(source);
        const auto sourceId = sourceKey(source);
        if (!copies.contains(base.toCaseFolded()) && !copies.contains(collision.toCaseFolded())
            && !versions.contains(versionPrefix(source, sourceId).toCaseFolded()))
            continue;
        const auto image = readImage(source);
        if (image.isNull())
            continue;
        const auto pixels = imageFingerprint(image);
        const QStringList stems{versionStem(source, pixels), collision, base};
        for (const auto &stem : stems) {
            const auto label = dir.filePath(labelName(stem));
            const auto name = imageName(stem);
            const auto key = stem.toCaseFolded();
            const bool found = yolo ? QFileInfo::exists(label) : coco.images.contains(imageLookupKey(name));
            const auto copy = dir.filePath(name);
            if (used.contains(key) || !found || !QFileInfo(copy).isFile())
                continue;
            const auto picture = readImage(copy);
            const auto owner = picture.text(sourceText);
            if ((!owner.isEmpty() && owner != sourceId) || !samePixels(picture, image))
                continue;
            // Older exports have no source identity. Only restore an unambiguous
            // bare filename within the current input, or a path-specific legacy name.
            if (owner.isEmpty() && stem == base) {
                const auto siblings = byStem.value(key);
                if (std::any_of(siblings.cbegin(), siblings.cend(), [&](const auto &path) {
                    return path != source && samePixels(readImage(path), image);
                }))
                    continue;
            }

            QVector<Annotation> boxes;
            const bool ok = yolo ? readYolo(label, catalog.names, image.size(), boxes)
                                 : readCoco(coco, name, catalog, image.size(), boxes);
            if (!ok) {
                *error = L::tr("Could not restore annotations for %1. Check the contents of %2.")
                    .arg(QFileInfo(source).fileName(), yolo ? labelName(stem) : QStringLiteral("annotations.json"));
                return false;
            }
            used.insert(key);
            const bool needsSourceConfirmation = owner.isEmpty() && stem == base;
            if (!needsSourceConfirmation)
                names_.insert(source, stem);
            saved.insert(source, {std::move(boxes), pixels, needsSourceConfirmation});
            break;
        }
    }
    return true;
}

void Output::associateLegacyImage(const QString &source)
{
    names_.insert(source, QFileInfo(source).completeBaseName());
}
