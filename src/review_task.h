#pragma once

#include "dataset.h"
#include "language.h"
#include "session.h"

// A single image is a one-frame review with no prefetch. Only folder tasks
// advance automatically and restrict detections to the configured classes.
class ReviewTask {
public:
    enum class Mode { Single, Folder };
    enum class State { Idle, Running, Ready, Empty, Failed, Manual, Restored };
    struct Frame {
        QString path;
        QByteArray pixels;
        Session session;
        State state = State::Idle;
        Notice error;
        QString details;
        QString contourWarning;
        QVector<QRectF> edits;
    };

    struct ContourExport {
        QStringList classes;
        QVector<DatasetImage> images;
        QStringList unsupported;
        bool hasContours = false;
    };

    ContourExport planExport(DatasetFormat format, const QStringList &classOrder) const;
    void open(Mode mode, const QStringList &paths, const QStringList &classes, const SavedBoxes &saved, bool contours);
    bool isFolder() const { return mode_ == Mode::Folder; }
    bool contours() const { return contours_; }
    const QStringList &classes() const { return classes_; }
    int index() const { return index_; }
    int count() const { return int(frames_.size()); }
    const Frame &current() const { return frames_.at(index_); }
    Frame &current() { return frames_[index_]; }
    State state() const { return current().state; }
    bool waiting() const { return state() == State::Idle || state() == State::Running; }
    bool canSave() const;
    bool canStep(int offset, bool detector, bool editing, bool readFailed) const;
    bool step(int offset, bool detector, bool editing, bool readFailed);
    bool dirty() const;
    int savedCount() const;
    void protect(const QRectF &bounds);
    void retry();
    void manual();

    bool needsInitialContours(int index) const;
    int wanted(bool currentReadable, bool detector) const;
    int job() const { return job_; }
    bool running() const { return job_ >= 0; }
    bool processingCurrent() const { return job_ == index_; }
    Frame &jobFrame() { return frames_[job_]; }
    QString start(int index);
    void cancel();
    void complete(const QVector<Annotation> &boxes, const QString &category = {}, bool automatic = true);
    void suggest(const QStringList &labels);
    void fail(const Notice &error, const QString &details);

private:
    bool needsWork(int index, bool detector) const;
    Mode mode_ = Mode::Single;
    QStringList classes_;
    QVector<Frame> frames_{Frame{}};
    int index_ = 0;
    int job_ = -1;
    State beforeJob_ = State::Idle;
    bool contours_ = false;
};
