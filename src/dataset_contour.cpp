#include "dataset_files.h"

#include "contour.h"
#include "language.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include <cmath>

using namespace DatasetFiles;

namespace {
QString prefix(const QString &source)
{
    return sourceKey(source).left(16) + u'-';
}

bool readState(const QJsonObject &record, const QImage &image, QVector<Annotation> &boxes)
{
    const auto entries = record.value("instances");
    if (record.value("version").toInt() != 1 || !entries.isArray())
        return false;
    bool ok = true;
    const auto number = [&ok](const QJsonValue &value) {
        const double result = value.toDouble();
        ok = ok && value.isDouble() && std::isfinite(result);
        return result;
    };
    for (const auto entry : entries.toArray()) {
        const auto item = entry.toObject();
        const auto rect = item.value("box").toArray();
        const auto outline = item.value("contour");
        if (rect.size() != 4 || !outline.isArray() || !item.value("class").isString()
            || !item.value("boxApproved").isBool() || !item.value("contourApproved").isBool())
            return false;
        Annotation box{{number(rect[0]), number(rect[1]), number(rect[2]), number(rect[3])},
                       item.value("class").toString(), item.value("boxApproved").toBool()};
        box.contourApproved = item.value("contourApproved").toBool();
        for (const auto ringValue : outline.toArray()) {
            const auto coords = ringValue.toArray();
            if (coords.size() < 6 || coords.size() % 2)
                return false;
            QPolygonF ring;
            for (qsizetype i = 0; i < coords.size(); i += 2)
                ring.append({number(coords[i]), number(coords[i + 1])});
            box.contour.append(std::move(ring));
        }
        if (!ok || !validInstance(box, image.size()))
            return false;
        boxes.append(std::move(box));
    }
    return !boxes.isEmpty() || record.value("emptyConfirmed").toBool();
}
}

bool DatasetFiles::validInstance(const Annotation &box, const QSize &size)
{
    const auto &rect = box.bounds;
    return std::isfinite(rect.x()) && std::isfinite(rect.y()) && std::isfinite(rect.width())
        && std::isfinite(rect.height()) && rect.isValid() && rect.intersects(QRectF(QPointF{}, QSizeF(size)))
        && (!box.contourApproved || (!box.contour.isEmpty() && !box.label.isEmpty()))
        && validContour(box.contour, size);
}

QString DatasetFiles::contourDirectory(const QDir &dir, DatasetFormat format)
{
    return dir.filePath(format == DatasetFormat::Yolo ? QStringLiteral(".aida/yolo") : QStringLiteral(".aida/coco"));
}

QString DatasetFiles::contourFile(const QDir &dir, DatasetFormat format, const QString &source, const QByteArray &pixels)
{
    return QDir(contourDirectory(dir, format)).filePath(prefix(source) + QString::fromLatin1(pixels.toHex().left(20))
                                                        + QStringLiteral(".json"));
}

QByteArray DatasetFiles::contourState(const QString &source, const QByteArray &pixels, const QString &stem,
                                      const QStringList &classes, const QVector<Annotation> &boxes)
{
    QJsonArray entries;
    for (const auto &box : boxes) {
        QJsonArray outline;
        for (const auto &ring : box.contour) {
            QJsonArray coords;
            for (const auto &point : ring) {
                coords.append(point.x());
                coords.append(point.y());
            }
            outline.append(coords);
        }
        const auto &r = box.bounds;
        entries.append(QJsonObject{{"box", QJsonArray{r.x(), r.y(), r.width(), r.height()}},
                                   {"class", box.label}, {"boxApproved", box.approved},
                                   {"contour", outline}, {"contourApproved", box.contourApproved}});
    }
    return QJsonDocument(QJsonObject{{"version", 1}, {"source", sourceKey(source)},
        {"pixels", QString::fromLatin1(pixels.toHex())}, {"detectionStem", stem},
        {"classes", QJsonArray::fromStringList(classes)}, {"emptyConfirmed", boxes.isEmpty()},
        {"instances", entries}}).toJson(QJsonDocument::Compact);
}

bool Output::restoreContours(const QStringList &paths, SavedBoxes &saved, const std::atomic_bool &stop, QString *error)
{
    const QDir directory(contourDirectory(QDir(directory_), format_));
    QSet<QString> prefixes;
    for (const auto &name : directory.entryList({QStringLiteral("*.json")}, QDir::Files))
        prefixes.insert(name.left(17));
    for (const auto &source : paths) {
        if (stop.load())
            return false;
        if (!prefixes.contains(prefix(source)))
            continue;
        const auto image = readImage(source);
        if (image.isNull())
            continue;
        const auto pixels = imageFingerprint(image);
        QFile file(contourFile(QDir(directory_), format_, source, pixels));
        if (!file.exists())
            continue;
        const auto record = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject{};
        SavedImage entry{{}, pixels, false, true};
        if (record.value("source").toString() != sourceKey(source)
            || record.value("pixels").toString().toLatin1() != pixels.toHex()
            || !readState(record, image, entry.boxes)) {
            *error = L::tr("Could not restore contour data for %1. Check %2.")
                .arg(QFileInfo(source).fileName(), file.fileName());
            return false;
        }
        const auto stem = record.value("detectionStem").toString();
        if (!stem.isEmpty() && QFileInfo(stem).fileName() == stem)
            names_.insert(source, stem);
        for (const auto value : record.value("classes").toArray()) {
            const auto name = value.toString();
            if (!name.isEmpty() && !classes_.contains(name, Qt::CaseInsensitive))
                classes_.append(name);
        }
        saved.insert(source, std::move(entry));
    }
    return true;
}
