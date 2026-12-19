#include "dataset.h"

#include "language.h"
#include "dataset_rows.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>

namespace {
bool writeFile(const QString &path, const QByteArray &content, QString *error)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.flush())
        return true;
    *error = L::tr("Could not write %1. %2").arg(QFileInfo(path).fileName(), file.errorString());
    return false;
}

class Bundle {
public:
    Bundle(const QDir &directory, const QStringList &classes, DatasetFormat format, bool segmentation)
        : directory_(directory), classes_(classes), yolo_(format == DatasetFormat::Yolo), segmentation_(segmentation) {}

    bool start(QString *error);
    bool add(const QString &name, const QImage &image, const QVector<Annotation> &boxes, QString *error);
    bool finish(QString *error) const;

private:
    QDir directory_;
    const QStringList &classes_;
    bool yolo_;
    bool segmentation_;
    QSet<QString> names_;
    QJsonArray images_;
    QJsonArray objects_;
};

bool Bundle::start(QString *error)
{
    if (directory_.mkdir(QStringLiteral("images")) && (!yolo_ || directory_.mkdir(QStringLiteral("labels"))))
        return true;
    *error = L::tr("Could not create the image or label directory.");
    return false;
}

bool Bundle::add(const QString &name, const QImage &image, const QVector<Annotation> &boxes, QString *error)
{
    QString base = name;
    for (int suffix = 2; names_.contains(base.toCaseFolded()); ++suffix)
        base = QStringLiteral("%1-%2").arg(name).arg(suffix);
    names_.insert(base.toCaseFolded());
    const auto imageFile = QStringLiteral("images/%1.png").arg(base);
    if (!image.save(directory_.filePath(imageFile), "PNG")) {
        *error = L::tr("Could not save exported image %1.").arg(base);
        return false;
    }

    const auto id = images_.size() + 1;
    QByteArray labels;
    auto *objects = yolo_ ? nullptr : &objects_;
    const bool written = segmentation_
        ? makeSegmentationRows(image.size(), boxes, classes_, labels, objects, {}, id, objects_.size() + 1, error)
        : makeRows(image, boxes, classes_, labels, objects, {}, id, objects_.size() + 1, error);
    if (!written)
        return false;
    if (yolo_)
        return writeFile(directory_.filePath(QStringLiteral("labels/%1.txt").arg(base)), labels, error);
    images_.append(QJsonObject{{"id", id}, {"file_name", imageFile}, {"width", image.width()}, {"height", image.height()}});
    return true;
}

bool Bundle::finish(QString *error) const
{
    if (yolo_) {
        return writeFile(directory_.filePath(QStringLiteral("classes.txt")), classFile(classes_), error);
    }
    QJsonArray categories;
    for (const auto &label : classes_)
        categories.append(QJsonObject{{"id", categories.size() + 1}, {"name", label}});
    const QJsonObject data{{"images", images_}, {"categories", categories}, {"annotations", objects_}};
    return writeFile(directory_.filePath(QStringLiteral("annotations.json")), QJsonDocument(data).toJson(), error);
}

template<class WriteImages>
bool publish(const QString &destination, const QStringList &classes, DatasetFormat format,
             QString *error, WriteImages writeImages, bool segmentation = false, const std::atomic_bool *stop = nullptr)
{
    const QFileInfo output(destination);
    QDir parent(output.absolutePath());
    if (output.exists() || !parent.exists() || output.fileName().isEmpty()) {
        *error = L::tr("Choose a new export directory with an existing parent directory.");
        return false;
    }
    QTemporaryDir staging(parent.filePath(QStringLiteral(".aida-export-XXXXXX")));
    if (!staging.isValid()) {
        *error = staging.errorString();
        return false;
    }
    Bundle bundle(QDir(staging.path()), classes, format, segmentation);
    if (!bundle.start(error) || !writeImages(bundle) || !bundle.finish(error))
        return false;
    if (stop && stop->load())
        return false;
    if (!parent.rename(QFileInfo(staging.path()).fileName(), output.fileName())) {
        *error = L::tr("Could not create the export directory. The name may already be in use.");
        return false;
    }
    staging.setAutoRemove(false);
    return true;
}
}

QByteArray classFile(const QStringList &classes)
{
    auto names = classes.join(u'\n').toUtf8();
    if (!classes.isEmpty())
        names.append('\n');
    return names;
}

bool makeRows(const QImage &image, const QVector<Annotation> &boxes, const QStringList &classes,
              QByteArray &yolo, QJsonArray *objects, const QList<qint64> &ids,
              qint64 imageId, qint64 objectId, QString *error)
{
    const QRectF imageArea(QPointF{}, QSizeF(image.size()));
    for (const auto &box : boxes) {
        const int category = classes.indexOf(box.label);
        const QRectF rect = box.bounds.intersected(imageArea);
        if (!box.approved || category < 0 || rect.isEmpty()) {
            *error = L::tr("Confirm all annotations and their classes before saving.");
            return false;
        }
        if (objects) {
            objects->append(QJsonObject{
                {"id", objectId++}, {"image_id", imageId}, {"category_id", ids.isEmpty() ? category + 1 : ids[category]},
                {"bbox", QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()}},
                {"area", rect.width() * rect.height()}, {"iscrowd", 0}, {"segmentation", QJsonArray{}}
            });
        } else {
            const auto number = [](double value) { return QByteArray::number(value, 'f', 8); };
            yolo += QByteArray::number(category) + ' ' + number(rect.center().x() / image.width())
                + ' ' + number(rect.center().y() / image.height()) + ' ' + number(rect.width() / image.width())
                + ' ' + number(rect.height() / image.height()) + '\n';
        }
    }
    return true;
}

QImage readImage(const QString &path, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto image = reader.read();
    if (image.isNull() && error)
        *error = reader.errorString();
    return image;
}

bool exportDataset(const QString &destination, const QString &imageName, const QImage &image,
                   const QVector<Annotation> &boxes, const QStringList &classes,
                   DatasetFormat format, QString *error)
{
    return publish(destination, classes, format, error, [&](Bundle &bundle) {
        return bundle.add(imageName, image, boxes, error);
    });
}

static bool exportImages(const QString &destination, const QVector<DatasetImage> &images,
                         const QStringList &classes, DatasetFormat format, bool segmentation, QString *error,
                         const std::atomic_bool *stop = nullptr)
{
    return publish(destination, classes, format, error, [&](Bundle &bundle) {
        for (const auto &entry : images) {
            if (stop && stop->load())
                return false;
            const QFileInfo file(entry.path);
            const auto image = readImage(entry.path, error);
            if (image.isNull() || (!entry.pixels.isEmpty() && imageFingerprint(image) != entry.pixels)) {
                *error = L::tr("The source image %1 is missing or changed.").arg(file.fileName());
                return false;
            }
            if (!bundle.add(file.completeBaseName(), image, entry.boxes, error)) {
                *error = file.fileName() + QStringLiteral(" — ") + *error;
                return false;
            }
        }
        return true;
    }, segmentation, stop);
}

bool exportDataset(const QString &destination, const QVector<DatasetImage> &images,
                   const QStringList &classes, DatasetFormat format, QString *error)
{
    return exportImages(destination, images, classes, format, false, error);
}

bool exportSegmentation(const QString &destination, const QVector<DatasetImage> &images,
                        const QStringList &classes, DatasetFormat format, QString *error,
                        const std::atomic_bool *stop)
{
    return exportImages(destination, images, classes, format, true, error, stop);
}
