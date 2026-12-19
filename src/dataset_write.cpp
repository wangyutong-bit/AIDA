#include "dataset_write.h"

#include "language.h"

#include <QImage>
#include <QTemporaryDir>

namespace DatasetFiles {
bool WriteBatch::lock(const QDir &dir, QString *error)
{
    auto lock = std::make_unique<QLockFile>(dir.filePath(QStringLiteral(".aida-save.lock")));
    if (!lock->tryLock(0)) {
        *error = L::tr("Could not lock the output folder for writing. Another save may be in progress.");
        return false;
    }
    locks_.push_back(std::move(lock));
    return true;
}

bool WriteBatch::write(const QString &path, const QByteArray &bytes, QString *error)
{
    auto file = std::make_unique<QSaveFile>(path);
    if (!file->open(QIODevice::WriteOnly) || file->write(bytes) != bytes.size()) {
        *error = L::tr("Could not write %1. %2").arg(path, file->errorString());
        return false;
    }
    changes_.push_back({path, std::move(file), {}});
    return true;
}

bool WriteBatch::writeImage(const QString &path, const QImage &image, QString *error)
{
    auto file = std::make_unique<QSaveFile>(path);
    if (!file->open(QIODevice::WriteOnly) || !image.save(file.get(), "PNG")) {
        *error = L::tr("Could not write image %1. %2").arg(path, file->errorString());
        return false;
    }
    changes_.push_back({path, std::move(file), {}});
    return true;
}

void WriteBatch::remove(const QString &path)
{
    if (QFileInfo::exists(path))
        changes_.push_back({path, nullptr, {}});
}

static bool restoreFile(const QString &path, const QString &backup)
{
    if (backup.isEmpty())
        return QFile::remove(path);
    QFile original(backup);
    QSaveFile target(path);
    if (!original.open(QIODevice::ReadOnly) || !target.open(QIODevice::WriteOnly))
        return false;
    while (!original.atEnd()) {
        const auto chunk = original.read(64 * 1024);
        if (chunk.isEmpty() || target.write(chunk) != chunk.size())
            return false;
    }
    return original.error() == QFileDevice::NoError && target.commit();
}

bool WriteBatch::commit(QString *error)
{
    // QSaveFile replaces a single file atomically. Keep the previous versions of
    // earlier files until the last replacement succeeds, preserving their layout.
    std::unique_ptr<QTemporaryDir> recovery;
    for (auto &change : changes_) {
        if (&change == &changes_.back() || !QFileInfo::exists(change.path))
            continue;
        if (!recovery)
            recovery = std::make_unique<QTemporaryDir>(root_.filePath(QStringLiteral(".aida-recovery-XXXXXX")));
        const auto relative = root_.relativeFilePath(QFileInfo(change.path).absoluteFilePath());
        change.backup = recovery->filePath(relative);
        if (!recovery->isValid() || !QDir().mkpath(QFileInfo(change.backup).absolutePath())
            || !QFile::copy(change.path, change.backup)) {
            *error = L::tr("Could not preserve the previous version of %1.").arg(change.path);
            return false;
        }
    }
    for (auto it = changes_.begin(); it != changes_.end(); ++it) {
        if (it->staged ? it->staged->commit() : QFile::remove(it->path))
            continue;
        *error = it->staged ? L::tr("Could not save %1. %2").arg(it->path, it->staged->errorString())
                            : L::tr("Could not remove the prior segmentation for %1.").arg(it->path);
        while (it != changes_.begin()) {
            --it;
            if (!restoreFile(it->path, it->backup)) {
                if (recovery)
                    recovery->setAutoRemove(false);
                *error += L::tr(" Could not roll back %1. Recovery copy: %2").arg(it->path, it->backup);
            }
        }
        return false;
    }
    return true;
}
}
