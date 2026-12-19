#pragma once

#include "annotation.h"

#include <QStringList>
#include <QVector>

class Session {
public:
    struct Review {
        int total = 0;
        int pending = 0;
        int named = 0;
    };

    const QVector<Annotation> &boxes() const { return boxes_; }
    const QString &category() const { return category_; }
    int selected() const { return selected_; }
    quint64 boxRevision() const { return boxRevision_; }
    bool dirty() const { return dirty_; }
    bool isSaved() const { return saved_ && !dirty_; }
    bool wasSaved() const { return saved_; }
    bool emptyOk() const { return emptyOk_; }
    bool contourProject() const { return contourProject_; }
    bool needsInitialContours() const { return saved_ && !contourProject_ && !boxes_.isEmpty(); }
    bool reviewed() const;
    QStringList categories() const;
    Review review() const;

    void reset();
    void restore(const QVector<Annotation> &boxes, bool contourProject = false);
    void saved() { saved_ = true; dirty_ = false; }
    void suggest(const QStringList &labels) { suggestions_ = labels; }
    void filter(const QString &label);
    void select(int index);
    bool visible(int index) const;
    int merge(const QVector<Annotation> &predictions, const QString &category, bool automatic,
              const QVector<QRectF> &edits = {});
    void add(const QRectF &bounds, const QString &label);
    void move(int index, const QRectF &bounds);
    void rename(int index, const QString &label);
    void remove();
    void approve();
    void approveVisible();
    void setContour(int index, const QList<QPolygonF> &contour);
    void approveContour();

private:
    QVector<Annotation> boxes_;
    QStringList suggestions_;
    QString category_;
    int selected_ = -1;
    quint64 boxRevision_ = 0;
    bool dirty_ = false;
    bool saved_ = false;
    bool emptyOk_ = false;
    bool contourProject_ = false;
};
