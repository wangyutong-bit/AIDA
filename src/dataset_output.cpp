#include "dataset_rows.h"

#include "language.h"
#include "dataset_files.h"
#include "dataset_write.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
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

struct ImageTarget {
    QString stem;
    bool writePicture;
};

ImageTarget resolveImage(const QDir &dir, const QString &source, const QImage &image, const QByteArray &pixels,
                         const QString &known, const QJsonArray &reservedImages)
{
    const auto sourceId = sourceKey(source);
    const auto original = QFileInfo(source).completeBaseName();
    const auto collision = collisionStem(source);
    const auto version = versionStem(source, pixels);
    QString freeStem;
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
                return {candidate, owner.isEmpty()};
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
    return {freeStem, true};
}

QJsonArray withoutImage(const QJsonArray &objects, qint64 id)
{
    QJsonArray kept;
    for (const auto entry : objects) {
        if (entry.toObject().value("image_id").toInteger() != id)
            kept.append(entry);
    }
    return kept;
}
}

ContourSelection selectContours(const QVector<Annotation> &boxes, DatasetFormat format,
                                const QList<qsizetype> &skipped)
{
    ContourSelection selection;
    for (qsizetype i = 0; i < boxes.size(); ++i) {
        const auto &box = boxes[i];
        if (!box.contourApproved || skipped.contains(i))
            continue;
        if (format == DatasetFormat::Yolo && box.contour.size() > 1)
            selection.unsupported.append(i);
        else
            selection.confirmed.append(box);
    }
    return selection;
}

Output::Output(const QString &directory, DatasetFormat format, const QStringList &classes)
    : directory_(directory), format_(format), classes_(classes) {}

bool Output::check(QString *error) const
{
    Catalog catalog;
    return readCatalog(QDir(directory_), format_, catalog, error) && compatible(catalog, classes_, error);
}

bool Output::save(const QString &source, const QImage &image, const QVector<Annotation> &boxes, QString *error,
                  bool contourProject, bool reviewed)
{
    return write(source, image, boxes, reviewed ? SaveMode::Detection : SaveMode::Draft, contourProject, {}, error);
}

bool Output::saveContours(const QString &source, const QImage &image, const QVector<Annotation> &boxes,
                          const QList<qsizetype> &skipped, bool emptyConfirmed, QString *error)
{
    if (boxes.isEmpty() != emptyConfirmed) {
        *error = L::tr("Confirm all annotations and their classes before saving.");
        return false;
    }
    return write(source, image, boxes, SaveMode::Contours, true, skipped, error);
}

bool Output::write(const QString &source, const QImage &image, const QVector<Annotation> &boxes,
                   SaveMode mode, bool contourProject, const QList<qsizetype> &skipped, QString *error)
{
    const QDir dir(directory_);
    WriteBatch batch(dir);
    if (!batch.lock(dir, error))
        return false;
    const Source input{source, image, imageFingerprint(image)};
    const auto state = contourFile(dir, format_, source, input.pixels);
    const bool storeReview = contourProject || QFileInfo::exists(state);
    if (image.isNull() || (mode == SaveMode::Draft && (!storeReview || boxes.isEmpty()))) {
        *error = L::tr("Confirm all annotations and their classes before saving.");
        return false;
    }
    auto names = classes_;
    for (const auto &box : boxes) {
        if (storeReview && !validInstance(box, image.size())) {
            *error = L::tr("Confirm all annotations and their classes before saving.");
            return false;
        }
        if (!box.label.isEmpty() && !names.contains(box.label, Qt::CaseInsensitive))
            names.append(box.label);
    }
    auto stem = names_.value(source);
    if (mode == SaveMode::Detection && !stageRecords(batch, input, boxes, mode, &stem, error))
        return false;

    if (storeReview) {
        if (!dir.mkpath(contourDirectory(dir, format_))) {
            *error = L::tr("Could not create the contour data directory.");
            return false;
        }
        if (!stageTraining(batch, input, boxes, mode, names, skipped, error)
            || !batch.write(state, contourState(source, input.pixels, stem, names, boxes), error))
            return false;
    }
    if (!batch.commit(error))
        return false;
    if (!stem.isEmpty())
        names_.insert(source, stem);
    if (flexibleClasses_)
        classes_ = names;
    return true;
}

bool Output::stageTraining(WriteBatch &batch, const Source &source, const QVector<Annotation> &boxes, SaveMode mode,
                           const QStringList &names, const QList<qsizetype> &skipped, QString *error) const
{
    const auto relative = format_ == DatasetFormat::Yolo ? QStringLiteral("segmentation/yolo")
                                                         : QStringLiteral("segmentation/coco");
    const QDir training(QDir(directory_).filePath(relative));
    // A rename or deletion in detection mode can invalidate an existing training label.
    if (mode != SaveMode::Contours && !training.exists())
        return true;
    const auto selection = selectContours(boxes, format_, skipped);
    if (mode == SaveMode::Contours && !selection.unsupported.isEmpty()) {
        const auto i = selection.unsupported.first();
        *error = L::tr("Cannot export contour for instance %1 (%2) in this format.").arg(i + 1).arg(boxes[i].label);
        return false;
    }
    const bool publish = !selection.confirmed.isEmpty() || boxes.isEmpty();
    if (!training.exists()) {
        if (!publish)
            return true;
        if (!QDir(directory_).mkpath(relative)) {
            *error = L::tr("Could not create the segmentation dataset directory.");
            return false;
        }
    }
    if (!batch.lock(training, error))
        return false;
    const Output dataset(training.path(), format_, names);
    if (!publish)
        return dataset.withdraw(batch, source, error);
    return dataset.stageRecords(batch, source, selection.confirmed, SaveMode::Contours, nullptr, error);
}

bool Output::withdraw(WriteBatch &batch, const Source &input, QString *error) const
{
    const auto &[source, image, pixels] = input;
    const QDir dir(directory_);
    const auto owner = sourceKey(source);
    const QStringList stems{QFileInfo(source).completeBaseName(), collisionStem(source), versionStem(source, pixels)};
    QString base;
    for (const auto &stem : stems) {
        const auto saved = readImage(dir.filePath(imageName(stem)));
        if (!saved.isNull() && saved.text(sourceText) == owner && samePixels(saved, image)) {
            base = stem;
            break;
        }
    }
    if (base.isEmpty())
        return true;
    const auto relative = imageName(base);
    if (format_ == DatasetFormat::Yolo) {
        batch.remove(dir.filePath(relative));
        batch.remove(dir.filePath(labelName(base)));
        return true;
    }
    Catalog catalog;
    if (!readCatalog(dir, format_, catalog, error))
        return false;
    if (!catalog.exists)
        return true;
    const auto key = imageLookupKey(relative);
    qint64 id = -1;
    QJsonArray images;
    for (const auto entry : catalog.coco.value("images").toArray()) {
        if (imageLookupKey(entry.toObject().value("file_name").toString()) == key)
            id = entry.toObject().value("id").toInteger();
        else
            images.append(entry);
    }
    if (id < 0)
        return true;
    const auto annotations = withoutImage(catalog.coco.value("annotations").toArray(), id);
    catalog.coco.insert("images", images);
    catalog.coco.insert("annotations", annotations);
    return batch.write(dataPath(dir, format_), QJsonDocument(catalog.coco).toJson(), error);
}

bool Output::stageRecords(WriteBatch &batch, const Source &input, const QVector<Annotation> &boxes,
                          SaveMode mode, QString *stem, QString *error) const
{
    const auto &[source, image, pixels] = input;
    const bool segmentation = mode == SaveMode::Contours;
    const QDir dir(directory_);
    Catalog catalog;
    if (!readCatalog(dir, format_, catalog, error) || (!segmentation && !flexibleClasses_ && !compatible(catalog, classes_, error)))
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
        if ((!segmentation && !box.approved) || box.label.isEmpty()) {
            *error = L::tr("Confirm all annotations and their classes before saving.");
            return false;
        }
        if (classes_.isEmpty() || flexibleClasses_)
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
    const auto target = resolveImage(dir, source, image, pixels, names_.value(source), reservedImages);
    const auto &base = target.stem;
    if (base.isEmpty()) {
        *error = L::tr("The output already contains a different image with the same name. %1")
            .arg(QFileInfo(source).completeBaseName());
        return false;
    }
    const auto relativeImage = imageName(base);
    const auto imagePath = dir.filePath(relativeImage);
    const auto oldObjects = catalog.coco.value("annotations").toArray();
    const auto imageId = yolo ? 0 : setImage(images, relativeImage, image);
    auto objects = withoutImage(oldObjects, imageId);
    auto *rows = yolo ? nullptr : &objects;
    const auto objectId = nextId(oldObjects);
    const bool written = segmentation
        ? makeSegmentationRows(image.size(), annotations, catalog.names, data, rows, catalog.ids, imageId, objectId, error)
        : makeRows(image, annotations, catalog.names, data, rows, catalog.ids, imageId, objectId, error);
    if (!written)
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

    if (target.writePicture) {
        auto tagged = image.convertToFormat(QImage::Format_ARGB32);
        tagged.setText(sourceText, sourceKey(source));
        if (!batch.writeImage(imagePath, tagged, error))
            return false;
    }
    if (yolo) {
        const auto names = classFile(catalog.names);
        if ((!catalog.exists || catalog.previous != names) && !batch.write(dataPath(dir, format_), names, error))
            return false;
    }
    if (stem)
        *stem = base;
    return batch.write(yolo ? dir.filePath(labelName(base)) : dataPath(dir, format_), data, error);
}
