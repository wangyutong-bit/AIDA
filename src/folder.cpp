#include "folder.h"

#include <QCollator>
#include <QDir>
#include <QImageReader>
#include <QLocale>

#include <algorithm>

QStringList Folder::images(const QString &directory)
{
    const auto formats = QImageReader::supportedImageFormats();
    const QDir dir(directory);
    auto files = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);
    files.erase(std::remove_if(files.begin(), files.end(), [&formats](const QFileInfo &file) {
        return !formats.contains(file.suffix().toLower().toLatin1());
    }), files.end());

    QCollator collator{QLocale(QLocale::English)};
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(files.begin(), files.end(), [&collator](const QFileInfo &a, const QFileInfo &b) {
        const auto left = a.fileName();
        const auto right = b.fileName();
        const int order = collator.compare(left, right);
        return order == 0 ? left < right : order < 0;
    });

    QStringList paths;
    for (const auto &file : files)
        paths.append(file.absoluteFilePath());
    return paths;
}

QStringList Folder::parseClasses(const QString &text)
{
    static const QRegularExpression name(QStringLiteral("^(?=.*[A-Za-z])[A-Za-z0-9 _-]+$"));
    QStringList labels;
    for (const auto &line : text.split(u'\n')) {
        const auto label = line.trimmed();
        if (label.isEmpty())
            continue;
        if (!name.match(label).hasMatch())
            return {};
        const auto clean = label.simplified();
        if (!labels.contains(clean, Qt::CaseInsensitive))
            labels.append(clean);
    }
    return labels;
}

void Folder::open(const QStringList &paths, const QStringList &classes, const SavedBoxes &saved)
{
    *this = Folder{};
    classes_ = classes;
    frames_.reserve(paths.size());
    int firstUnsaved = -1;
    for (const auto &path : paths) {
        Frame frame;
        frame.path = path;
        const auto result = saved.constFind(path);
        if (result != saved.cend()) {
            frame.session.restore(result->boxes);
            frame.pixels = result->pixels;
            frame.state = State::Restored;
        } else if (firstUnsaved < 0) {
            firstUnsaved = int(frames_.size());
        }
        frames_.append(std::move(frame));
    }
    index_ = firstUnsaved >= 0 ? firstUnsaved : qMax(0, count() - 1);
}

bool Folder::step(int offset)
{
    const int next = index_ + offset;
    if (next < 0 || next >= count())
        return false;
    index_ = next;
    return true;
}

bool Folder::dirty() const
{
    return std::any_of(frames_.cbegin(), frames_.cend(), [](const Frame &frame) { return frame.session.dirty(); });
}

int Folder::savedCount() const
{
    return int(std::count_if(frames_.cbegin(), frames_.cend(), [](const Frame &frame) { return frame.session.isSaved(); }));
}

void Folder::protect(const QRectF &bounds)
{
    auto &frame = current();
    if (frame.state == State::Idle || frame.state == State::Running || frame.state == State::Failed)
        frame.edits.append(bounds);
}

void Folder::manual()
{
    auto &frame = current();
    frame.state = State::Manual;
    frame.edits.clear();
}

void Folder::retry()
{
    auto &frame = current();
    if (frame.state == State::Failed) {
        frame.error = {};
        frame.details.clear();
        frame.state = State::Idle;
    }
}

int Folder::wanted(bool currentReadable) const
{
    for (int i = currentReadable ? index_ : index_ + 1; i < count() && i <= index_ + 1; ++i) {
        const auto &frame = frames_[i];
        if (frame.state == State::Idle || frame.state == State::Running)
            return i;
    }
    return -1;
}

const QString &Folder::start(int index)
{
    job_ = index;
    auto &frame = frames_[index];
    frame.state = State::Running;
    return frame.path;
}

void Folder::cancel()
{
    if (job_ >= 0) {
        frames_[job_].state = State::Idle;
        job_ = -1;
    }
}

void Folder::complete(const QVector<Annotation> &boxes)
{
    auto &frame = frames_[job_];
    frame.session.merge(boxes, {}, true, frame.edits);
    frame.edits.clear();
    frame.state = boxes.isEmpty() ? State::Empty : State::Ready;
    job_ = -1;
}

void Folder::fail(const Notice &error, const QString &details)
{
    auto &frame = frames_[job_];
    frame.state = State::Failed;
    frame.error = error;
    frame.details = details;
    job_ = -1;
}
