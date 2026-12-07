#include "dataset_rows.h"

#include "language.h"
#include "dataset_files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>

#include <algorithm>

using namespace DatasetFiles;

namespace {
bool compatible(const Catalog &catalog, const QStringList &classes, QString *error)
{
    if (classes.isEmpty())
        return true;
    for (int i = 0; i < catalog.names.size(); ++i) {
        if (i >= classes.size() || !sameCategory(classes[i], catalog.names[i])) {
            *error = L::tr("The existing category IDs do not match this class list. Use the existing class order or choose a different output folder.");
            return false;
        }
    }
    return true;
}

qint64 nextId(const QJsonArray &array)
{
    qint64 id = 0;
    for (const auto value : array)
        id = qMax(id, value.toObject().value("id").toInteger());
    return id + 1;
}

qint64 setImage(QJsonArray &images, const QString &name, const QImage &image)
{
    for (const auto value : images) {
        const auto entry = value.toObject();
        if (imageLookupKey(entry.value("file_name").toString()) == imageLookupKey(name))
            return entry.value("id").toInteger();
    }
    const auto id = nextId(images);
    images.append(QJsonObject{{"id", id}, {"file_name", name}, {"width", image.width()}, {"height", image.height()}});
    return id;
}

bool stage(QSaveFile &file, const QByteArray &bytes, QString *error)
{
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size())
        return true;
    *error = L::tr("Could not write %1. %2").arg(file.fileName(), file.errorString());
    return false;
}

bool commit(QSaveFile &file, QString *error)
{
    if (file.commit())
        return true;
    *error = L::tr("Could not save %1. %2").arg(file.fileName(), file.errorString());
    return false;
}

}

Output::Output(const QString &directory, DatasetFormat format, const QStringList &classes)
    : directory_(directory), format_(format), classes_(classes) {}

bool Output::check(QString *error) const
{
    Catalog catalog;
    return readCatalog(QDir(directory_), format_, catalog, error) && compatible(catalog, classes_, error);
}

bool Output::save(const QString &source, const QImage &image, const QVector<Annotation> &boxes, QString *error)
{
    const QDir dir(directory_);
    QLockFile lock(dir.filePath(QStringLiteral(".aida-save.lock")));
    if (!lock.tryLock(0)) {
        *error = L::tr("Could not lock the output folder for writing. Another save may be in progress.");
        return false;
    }

    Catalog catalog;
    if (!readCatalog(dir, format_, catalog, error) || !compatible(catalog, classes_, error))
        return false;
    const bool yolo = format_ == DatasetFormat::Yolo;
    auto categories = catalog.coco.value("categories").toArray();
    const auto addClass = [&](const QString &name) {
        for (int i = 0; i < catalog.names.size(); ++i) {
            if (sameCategory(name, catalog.names[i]))
                return catalog.names[i];
        }
        if (!yolo) {
            const auto id = nextId(categories);
            catalog.ids.append(id);
            categories.append(QJsonObject{{"id", id}, {"name", name}});
        }
        catalog.names.append(name);
        return name;
    };
    for (const auto &name : classes_)
        addClass(name);
    auto annotations = boxes;
    for (auto &box : annotations) {
        if (!box.approved || box.label.isEmpty()) {
            *error = L::tr("Confirm all annotations and their classes before saving.");
            return false;
        }
        if (classes_.isEmpty())
            box.label = addClass(box.label);
        else {
            for (const auto &name : catalog.names) {
                if (sameCategory(name, box.label))
                    box.label = name;
            }
        }
    }

    QByteArray data;
    auto images = catalog.coco.value("images").toArray();
    auto reservedImages = images;
    if (yolo && QFileInfo::exists(dataPath(dir, DatasetFormat::Coco))) {
        Catalog coco;
        if (!readCatalog(dir, DatasetFormat::Coco, coco, error))
            return false;
        reservedImages = coco.coco.value("images").toArray();
    }
    const auto sourceId = sourceKey(source);
    const auto known = names_.value(source);
    const auto original = QFileInfo(source).completeBaseName();
    const auto collision = collisionStem(source);
    const auto version = versionStem(source, imageFingerprint(image));
    QString base;
    QString freeStem;
    bool newImage = false;
    bool tagLegacy = false;
    QStringList candidates{known, original, collision, version};
    candidates.removeAll(QString{});
    candidates.removeDuplicates();
    for (const auto &candidate : candidates) {
        const auto name = imageName(candidate);
        const auto path = dir.filePath(name);
        if (QFileInfo::exists(path)) {
            const auto saved = readImage(path);
            const auto owner = saved.text(sourceText);
            if ((owner == sourceId || (candidate == known && owner.isEmpty())) && samePixels(saved, image)) {
                base = candidate;
                tagLegacy = owner.isEmpty();
                break;
            }
            continue;
        }
        const bool reserved = std::any_of(reservedImages.cbegin(), reservedImages.cend(), [&name](const auto &entry) {
            return sameCategory(entry.toObject().value("file_name").toString(), name);
        });
        if (freeStem.isEmpty() && candidate != collision && !reserved
            && !QFileInfo::exists(dir.filePath(labelName(candidate))))
            freeStem = candidate;
    }
    if (base.isEmpty()) {
        base = freeStem;
        newImage = true;
    }
    if (base.isEmpty()) {
        *error = L::tr("The output already contains a different image with the same name. %1").arg(original);
        return false;
    }
    const auto relativeImage = imageName(base);
    const auto imagePath = dir.filePath(relativeImage);
    const auto oldObjects = catalog.coco.value("annotations").toArray();
    QJsonArray objects;
    const auto imageId = yolo ? 0 : setImage(images, relativeImage, image);
    for (const auto object : oldObjects) {
        if (object.toObject().value("image_id").toInteger() != imageId)
            objects.append(object);
    }
    if (!makeRows(image, annotations, catalog.names, data, yolo ? nullptr : &objects, catalog.ids,
                  imageId, nextId(oldObjects), error))
        return false;
    if (!yolo) {
        catalog.coco.insert("images", images);
        catalog.coco.insert("categories", categories);
        catalog.coco.insert("annotations", objects);
        data = QJsonDocument(catalog.coco).toJson();
    }
    if (!dir.mkpath(QStringLiteral("images")) || (yolo && !dir.mkpath(QStringLiteral("labels")))) {
        *error = L::tr("Could not create the image or labels directory.");
        return false;
    }

    QSaveFile annotation(yolo ? dir.filePath(labelName(base)) : dataPath(dir, format_));
    QSaveFile mapping(dataPath(dir, format_));
    QSaveFile picture(imagePath);
    const auto names = classFile(catalog.names);
    const bool changeMapping = yolo && (!catalog.exists || catalog.previous != names);
    if (!stage(annotation, data, error) || (changeMapping && !stage(mapping, names, error)))
        return false;
    if (newImage || tagLegacy) {
        // Keep source identity with the image so both export formats read the same owner.
        auto tagged = image.convertToFormat(QImage::Format_ARGB32);
        tagged.setText(sourceText, sourceId);
        if (!picture.open(QIODevice::WriteOnly) || !tagged.save(&picture, "PNG")) {
            *error = L::tr("Could not write image %1. %2").arg(relativeImage, picture.errorString());
            return false;
        }
    }

    // Publish the annotation last, leaving its previous version intact if any earlier write fails.
    if ((newImage || tagLegacy) && !commit(picture, error))
        return false;
    if (changeMapping && !commit(mapping, error)) {
        if (newImage)
            QFile::remove(imagePath);
        return false;
    }
    if (!commit(annotation, error)) {
        if (newImage)
            QFile::remove(imagePath);
        if (changeMapping && catalog.exists) {
            QSaveFile previous(dataPath(dir, format_));
            QString rollbackError;
            if (!stage(previous, catalog.previous, &rollbackError) || !commit(previous, &rollbackError))
                *error += L::tr(" Could not restore the class list. %1").arg(rollbackError);
        } else if (changeMapping) {
            QFile::remove(dataPath(dir, format_));
        }
        return false;
    }
    names_.insert(source, base);
    return true;
}
