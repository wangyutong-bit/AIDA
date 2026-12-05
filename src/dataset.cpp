#include "dataset.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

namespace {
bool writeFile(const QString &path, const QByteArray &content, QString *error)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.flush())
        return true;
    *error = QStringLiteral("无法写入 %1。%2").arg(QFileInfo(path).fileName(), file.errorString());
    return false;
}
}

bool exportDataset(const QString &destination, const QString &imageName, const QImage &image,
                   const QVector<Annotation> &boxes, const QStringList &classes,
                   DatasetFormat format, QString *error)
{
    const QFileInfo output(destination);
    QDir parent(output.absolutePath());
    if (output.exists() || !parent.exists() || output.fileName().isEmpty()) {
        *error = QStringLiteral("请选择一个尚不存在的导出目录，其上级目录必须存在。");
        return false;
    }

    QTemporaryDir staging(parent.filePath(QStringLiteral(".aida-export-XXXXXX")));
    if (!staging.isValid()) {
        *error = staging.errorString();
        return false;
    }
    QDir bundle(staging.path());
    const QString imageFile = QStringLiteral("images/%1.png").arg(imageName);
    if (!bundle.mkdir(QStringLiteral("images")) || !image.save(bundle.filePath(imageFile), "PNG")) {
        *error = QStringLiteral("无法保存导出图像。");
        return false;
    }

    QByteArray yolo;
    QJsonArray objects;
    const QRectF imageArea(QPointF(0, 0), QSizeF(image.size()));
    for (const Annotation &box : boxes) {
        const int category = classes.indexOf(box.label);
        const QRectF rect = box.bounds.intersected(imageArea);
        if (!box.approved || category < 0 || rect.isEmpty()) {
            *error = QStringLiteral("导出前请确认所有标注及其类别。");
            return false;
        }
        if (format == DatasetFormat::Yolo) {
            const auto number = [](double value) { return QByteArray::number(value, 'f', 8); };
            yolo += QByteArray::number(category) + ' ' + number(rect.center().x() / image.width())
                + ' ' + number(rect.center().y() / image.height())
                + ' ' + number(rect.width() / image.width())
                + ' ' + number(rect.height() / image.height()) + '\n';
        } else {
            objects.append(QJsonObject{
                {"id", objects.size() + 1}, {"image_id", 1}, {"category_id", category + 1},
                {"bbox", QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()}},
                {"area", rect.width() * rect.height()}, {"iscrowd", 0},
                {"segmentation", QJsonArray{}}
            });
        }
    }

    if (format == DatasetFormat::Yolo) {
        if (!bundle.mkdir(QStringLiteral("labels"))) {
            *error = QStringLiteral("无法创建标签目录。");
            return false;
        }
        if (!writeFile(bundle.filePath(QStringLiteral("labels/%1.txt").arg(imageName)), yolo, error)
            || !writeFile(bundle.filePath(QStringLiteral("classes.txt")),
                          (classes.join(u'\n') + (classes.isEmpty() ? QString{} : QStringLiteral("\n"))).toUtf8(), error))
            return false;
    } else {
        QJsonArray categories;
        for (const QString &label : classes)
            categories.append(QJsonObject{{"id", categories.size() + 1}, {"name", label}});
        const QJsonObject data{
            {"images", QJsonArray{QJsonObject{{"id", 1}, {"file_name", imageFile},
                                               {"width", image.width()}, {"height", image.height()}}}},
            {"categories", categories}, {"annotations", objects}
        };
        if (!writeFile(bundle.filePath(QStringLiteral("annotations.json")), QJsonDocument(data).toJson(), error))
            return false;
    }

    if (!parent.rename(QFileInfo(staging.path()).fileName(), output.fileName())) {
        *error = QStringLiteral("无法创建导出目录，目标名称可能已被占用。");
        return false;
    }
    staging.setAutoRemove(false);
    return true;
}
