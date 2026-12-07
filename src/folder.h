#pragma once

#include "dataset.h"
#include "language.h"
#include "session.h"

class Folder {
public:
    enum class State { Idle, Running, Ready, Empty, Failed, Manual, Restored };

    struct Frame {
        QString path;
        QByteArray pixels;
        Session session;
        State state = State::Idle;
        Notice error;
        QString details;
        QVector<QRectF> edits;
    };

    static QStringList images(const QString &directory);
    static QStringList parseClasses(const QString &text);

    void open(const QStringList &paths, const QStringList &classes, const SavedBoxes &saved);
    bool active() const { return !frames_.isEmpty(); }
    const QStringList &classes() const { return classes_; }
    const QVector<Frame> &frames() const { return frames_; }
    int index() const { return index_; }
    int count() const { return int(frames_.size()); }
    const Frame &current() const { return frames_[index_]; }
    Frame &current() { return frames_[index_]; }
    bool step(int offset);
    bool dirty() const;
    int savedCount() const;
    void protect(const QRectF &bounds);
    void retry();
    void manual();

    int wanted(bool currentReadable) const;
    int job() const { return job_; }
    Frame &jobFrame() { return frames_[job_]; }
    const QString &start(int index);
    void cancel();
    void complete(const QVector<Annotation> &boxes);
    void fail(const Notice &error, const QString &details);

private:
    QStringList classes_;
    QVector<Frame> frames_;
    int index_ = 0;
    int job_ = -1;
};
