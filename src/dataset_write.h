#pragma once

#include <QDir>
#include <QLockFile>
#include <QSaveFile>

#include <memory>
#include <vector>

class QImage;

namespace DatasetFiles {
// One image save can update both a project and its segmentation dataset.
// Hold both locks until every staged file, including the review state, is published.
class WriteBatch {
public:
    explicit WriteBatch(const QDir &root) : root_(root) {}

    bool lock(const QDir &dir, QString *error);
    bool write(const QString &path, const QByteArray &bytes, QString *error);
    bool writeImage(const QString &path, const QImage &image, QString *error);
    void remove(const QString &path);
    bool commit(QString *error);

private:
    struct Change {
        QString path;
        std::unique_ptr<QSaveFile> staged;
        QString backup;
    };

    QDir root_;
    std::vector<std::unique_ptr<QLockFile>> locks_;
    std::vector<Change> changes_;
};
}
