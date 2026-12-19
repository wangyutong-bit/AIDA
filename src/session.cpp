#include "session.h"

#include <algorithm>

namespace {
double overlap(const QRectF &a, const QRectF &b)
{
    const auto intersection = a.intersected(b);
    const double shared = intersection.width() * intersection.height();
    return shared / (a.width() * a.height() + b.width() * b.height() - shared);
}
}

bool Session::reviewed() const
{
    return emptyOk_ || (!boxes_.isEmpty() && std::all_of(boxes_.cbegin(), boxes_.cend(), [](const auto &box) {
        return box.approved;
    }));
}

QStringList Session::categories() const
{
    QStringList labels;
    const auto add = [&labels](const QString &label) {
        if (!label.isEmpty() && !labels.contains(label, Qt::CaseInsensitive))
            labels.append(label);
    };
    for (const auto &box : boxes_)
        add(box.label);
    for (const auto &label : suggestions_)
        add(label);
    add(category_);
    return labels;
}

Session::Review Session::review() const
{
    Review progress;
    for (int index = 0; index < boxes_.size(); ++index) {
        if (!visible(index))
            continue;
        ++progress.total;
        if (!boxes_[index].approved) {
            ++progress.pending;
            if (!boxes_[index].label.isEmpty())
                ++progress.named;
        }
    }
    return progress;
}

void Session::reset()
{
    const auto revision = boxRevision_ + 1;
    *this = Session{};
    boxRevision_ = revision;
}

void Session::restore(const QVector<Annotation> &boxes, bool contourProject)
{
    reset();
    boxes_ = boxes;
    contourProject_ = contourProject;
    emptyOk_ = boxes_.isEmpty();
    saved();
}

void Session::filter(const QString &label)
{
    category_ = label;
    select(selected_);
}

void Session::select(int index)
{
    selected_ = visible(index) ? index : -1;
}

bool Session::visible(int index) const
{
    return index >= 0 && index < boxes_.size() && inCategory(boxes_[index].label, category_);
}

int Session::merge(const QVector<Annotation> &predictions, const QString &category, bool automatic,
                   const QVector<QRectF> &edits)
{
    QVector<Annotation> candidates;
    for (const auto &box : predictions) {
        const bool edited = std::any_of(edits.cbegin(), edits.cend(), [&box](const QRectF &bounds) {
            return overlap(box.bounds, bounds) >= 0.6;
        });
        if (!edited && (box.label.isEmpty() || inCategory(box.label, category)))
            candidates.append(box);
    }

    struct Match {
        int candidate;
        int saved;
        double iou;
    };
    QVector<Match> matches;
    for (int candidate = 0; candidate < candidates.size(); ++candidate) {
        const auto &box = candidates[candidate];
        for (int saved = 0; saved < boxes_.size(); ++saved) {
            if (!sameCategory(box.label, boxes_[saved].label))
                continue;
            const double iou = overlap(box.bounds, boxes_[saved].bounds);
            if (iou >= 0.6)
                matches.append({candidate, saved, iou});
        }
    }
    // Match against existing boxes once each, giving exact repeats priority.
    std::stable_sort(matches.begin(), matches.end(), [](const Match &a, const Match &b) {
        return a.iou > b.iou;
    });
    QVector<bool> matchedCandidates(candidates.size(), false);
    QVector<bool> matchedSaved(boxes_.size(), false);
    bool addedContour = false;
    for (const auto &match : matches) {
        if (matchedCandidates[match.candidate] || matchedSaved[match.saved])
            continue;
        matchedCandidates[match.candidate] = true;
        matchedSaved[match.saved] = true;
        auto &box = boxes_[match.saved];
        const auto &contour = candidates[match.candidate].contour;
        if (box.contour.isEmpty() && !contour.isEmpty()) {
            box.contour = contour;
            box.contourApproved = false;
            addedContour = true;
        }
    }

    int firstVisible = -1;
    int added = 0;
    for (int index = 0; index < candidates.size(); ++index) {
        if (matchedCandidates[index])
            continue;
        const auto &box = candidates[index];
        if (firstVisible < 0 && inCategory(box.label, category_))
            firstVisible = int(boxes_.size());
        boxes_.append(box);
        addedContour = addedContour || !box.contour.isEmpty();
        ++added;
    }
    if (added) {
        emptyOk_ = false;
        dirty_ = dirty_ || saved_ || !automatic;
        if (!automatic && firstVisible >= 0)
            select(firstVisible);
    }
    if (addedContour) {
        contourProject_ = true;
        dirty_ = dirty_ || saved_ || !automatic;
    }
    return added;
}

void Session::add(const QRectF &bounds, const QString &label)
{
    boxes_.append({bounds, label, true});
    select(int(boxes_.size()) - 1);
    emptyOk_ = false;
    dirty_ = true;
}

void Session::move(int index, const QRectF &bounds)
{
    if (!visible(index))
        return;
    if (boxes_.at(index).bounds == bounds)
        return;
    ++boxRevision_;
    boxes_[index].bounds = bounds;
    dirty_ = true;
}

void Session::rename(int index, const QString &label)
{
    if (index < 0 || index >= boxes_.size() || boxes_[index].label == label)
        return;
    if (!sameCategory(boxes_[index].label, label))
        boxes_[index].contourApproved = false;
    ++boxRevision_;
    boxes_[index].label = label;
    select(selected_);
    dirty_ = true;
}

void Session::remove()
{
    if (selected_ < 0)
        return;
    boxes_.removeAt(selected_);
    ++boxRevision_;
    select(qMin(selected_, int(boxes_.size()) - 1));
    dirty_ = true;
}

void Session::approve()
{
    if (selected_ < 0 || boxes_.at(selected_).label.isEmpty())
        return;
    boxes_[selected_].approved = true;
    dirty_ = true;
}

void Session::approveVisible()
{
    if (boxes_.isEmpty())
        emptyOk_ = true;
    for (auto &box : boxes_) {
        if (!box.label.isEmpty() && inCategory(box.label, category_))
            box.approved = true;
    }
    dirty_ = true;
}

void Session::setContour(int index, const QList<QPolygonF> &contour)
{
    if (index < 0 || index >= boxes_.size() || boxes_[index].contour == contour)
        return;
    auto &box = boxes_[index];
    ++boxRevision_;
    box.contour = contour;
    box.contourApproved = false;
    contourProject_ = true;
    dirty_ = true;
}

void Session::approveContour()
{
    if (!visible(selected_))
        return;
    auto &box = boxes_[selected_];
    if (box.label.isEmpty() || box.contour.isEmpty() || box.contourApproved)
        return;
    ++boxRevision_;
    box.contourApproved = true;
    dirty_ = true;
}
