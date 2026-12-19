#pragma once

#include "annotation.h"

#include <QImage>
#include <QHash>
#include <QStringList>
#include <QVector>

#include <atomic>

namespace DatasetFiles { class WriteBatch; }

enum class DatasetFormat { Yolo, Coco };
struct SavedImage {
    QVector<Annotation> boxes;
    QByteArray pixels;
    bool needsSourceConfirmation = false;
    bool contourProject = false;
};
using SavedBoxes = QHash<QString, SavedImage>;

struct ContourSelection {
    QVector<Annotation> confirmed;
    QList<qsizetype> unsupported;
};

ContourSelection selectContours(const QVector<Annotation> &boxes, DatasetFormat format,
                                const QList<qsizetype> &skipped = {});

class Output {
public:
    Output() = default;
    Output(const QString &directory, DatasetFormat format, const QStringList &classes);
    bool active() const { return !directory_.isEmpty(); }
    DatasetFormat format() const { return format_; }
    const QString &directory() const { return directory_; }
    const QStringList &classes() const { return classes_; }
    void setClasses(const QStringList &classes) { classes_ = classes; }
    void allowNewClasses() { flexibleClasses_ = true; }
    static QList<DatasetFormat> existing(const QString &directory);
    bool check(QString *error) const;
    bool restore(const QStringList &paths, SavedBoxes &saved, const std::atomic_bool &stop, QString *error);
    void associateLegacyImage(const QString &source);
    bool save(const QString &source, const QImage &image, const QVector<Annotation> &boxes, QString *error,
              bool contourProject = false, bool reviewed = true);
    bool saveContours(const QString &source, const QImage &image, const QVector<Annotation> &boxes,
                      const QList<qsizetype> &skipped, bool emptyConfirmed, QString *error);

private:
    struct Source {
        const QString &path;
        const QImage &image;
        QByteArray pixels;
    };
    enum class SaveMode { Detection, Contours, Draft };
    bool write(const QString &source, const QImage &image, const QVector<Annotation> &boxes, SaveMode mode,
               bool contourProject, const QList<qsizetype> &skipped, QString *error);
    bool stageTraining(DatasetFiles::WriteBatch &batch, const Source &source, const QVector<Annotation> &boxes,
                       SaveMode mode, const QStringList &names, const QList<qsizetype> &skipped, QString *error) const;
    bool stageRecords(DatasetFiles::WriteBatch &batch, const Source &source, const QVector<Annotation> &boxes,
                      SaveMode mode, QString *stem, QString *error) const;
    bool withdraw(DatasetFiles::WriteBatch &batch, const Source &source, QString *error) const;
    bool restoreContours(const QStringList &paths, SavedBoxes &saved, const std::atomic_bool &stop, QString *error);
    QString directory_;
    DatasetFormat format_ = DatasetFormat::Yolo;
    QStringList classes_;
    bool flexibleClasses_ = false;
    QHash<QString, QString> names_;
};

struct DatasetImage {
    QString path;
    QVector<Annotation> boxes;
    QByteArray pixels;
};

QImage readImage(const QString &path, QString *error = nullptr);
QByteArray imageFingerprint(const QImage &image);

// An export is published as a new directory only after every file is written.
bool exportDataset(const QString &destination, const QString &imageName, const QImage &image,
                   const QVector<Annotation> &boxes, const QStringList &classes,
                   DatasetFormat format, QString *error);
bool exportDataset(const QString &destination, const QVector<DatasetImage> &images,
                   const QStringList &classes, DatasetFormat format, QString *error);
bool exportSegmentation(const QString &destination, const QVector<DatasetImage> &images,
                        const QStringList &classes, DatasetFormat format, QString *error,
                        const std::atomic_bool *stop = nullptr);

