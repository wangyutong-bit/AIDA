#pragma once

#include "annotation.h"

#include <QImage>
#include <QHash>
#include <QStringList>
#include <QVector>

#include <atomic>

enum class DatasetFormat { Yolo, Coco };
struct SavedImage {
    QVector<Annotation> boxes;
    QByteArray pixels;
    bool needsSourceConfirmation = false;
};
using SavedBoxes = QHash<QString, SavedImage>;

class Output {
public:
    Output() = default;
    Output(const QString &directory, DatasetFormat format, const QStringList &classes);
    bool active() const { return !directory_.isEmpty(); }
    const QString &directory() const { return directory_; }
    const QStringList &classes() const { return classes_; }
    void setClasses(const QStringList &classes) { classes_ = classes; }
    static QList<DatasetFormat> existing(const QString &directory);
    bool check(QString *error) const;
    bool restore(const QStringList &paths, SavedBoxes &saved, const std::atomic_bool &stop, QString *error);
    void associateLegacyImage(const QString &source);
    bool save(const QString &source, const QImage &image, const QVector<Annotation> &boxes, QString *error);

private:
    QString directory_;
    DatasetFormat format_ = DatasetFormat::Yolo;
    QStringList classes_;
    QHash<QString, QString> names_;
};

struct DatasetImage {
    QString path;
    QVector<Annotation> boxes;
};

QImage readImage(const QString &path, QString *error = nullptr);
QByteArray imageFingerprint(const QImage &image);

// An export is published as a new directory only after every file is written.
bool exportDataset(const QString &destination, const QString &imageName, const QImage &image,
                   const QVector<Annotation> &boxes, const QStringList &classes,
                   DatasetFormat format, QString *error);
bool exportDataset(const QString &destination, const QVector<DatasetImage> &images,
                   const QStringList &classes, DatasetFormat format, QString *error);

