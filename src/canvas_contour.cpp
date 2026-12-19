#include "canvas.h"

#include "contour.h"
#include "language.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QPainter>
#include <QTransform>

#include <utility>

bool Canvas::armContour()
{
    if (!showContours_ || image_.isNull())
        return false;
    cancelGesture();
    contourDrawing_ = true;
    contourTarget_ = selected_;
    emit contourEditStarted(contourTarget_);
    updateContourDraft();
    setFocus();
    return true;
}

bool Canvas::contourKey(int key)
{
    if (!contourDrawing_)
        return false;
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        finishContour();
        return true;
    }
    if (key == Qt::Key_Backspace) {
        if (!draft_.isEmpty())
            draft_.removeLast();
        updateContourDraft();
        return true;
    }
    return false;
}

void Canvas::updateContourDraft()
{
    contourPointer_.reset();
    draftConflicts_.clear();
    emit contourMessage(L::tr("Vertices %1 · Enter or first point closes · Backspace or Ctrl+Z undoes · Esc cancels").arg(draft_.size()));
    update();
}

void Canvas::finishContour()
{
    if (!contourDrawing_)
        return;
    setFocus();
    contourPointer_.reset();
    const QList<QPolygonF> rings{draft_};
    if (!validContour(rings, image_.size(), &draftConflicts_)) {
        emit contourMessage(draftConflicts_.isEmpty()
            ? L::tr("Add at least three distinct, non-collinear points.")
            : L::tr("Remove crossings on the highlighted edges. Backspace undoes the last point."));
        update();
        return;
    }
    const int target = contourTarget_;
    emit contourChanged(target, rings);
}

bool Canvas::applyContour(int index, const QList<QPolygonF> &rings)
{
    if (!validContour(rings, image_.size())) {
        emit contourMessage(L::tr("The edited edges intersect or collapse. Adjust the vertex and try again."));
        return false;
    }
    emit contourMessage({});
    emit contourChanged(index, rings);
    return true;
}

QPair<int, int> Canvas::vertexAt(const QPointF &screen) const
{
    QPair<int, int> found{-1, -1};
    if (!visible(selected_))
        return found;
    double best = 7;
    const auto &rings = boxes_.at(selected_).contour;
    for (int r = 0; r < rings.size(); ++r) {
        for (int i = 0; i < rings[r].size(); ++i) {
            const double distance = QLineF(screen, origin() + rings[r][i] * scale()).length();
            if (distance <= best) {
                found = {r, i};
                best = distance;
            }
        }
    }
    return found;
}

bool Canvas::pressContour(const QPointF &screen, Qt::KeyboardModifiers modifiers)
{
    const auto point = clamp(imagePoint(screen));
    if (contourDrawing_) {
        const bool first = draft_.isEmpty();
        if (first) {
            const bool insideSelected = visible(selected_) && (boxes_.at(selected_).bounds.contains(point)
                || contourPath(boxes_.at(selected_).contour).contains(point));
            contourTarget_ = insideSelected ? selected_ : hit(point);
        }
        if (draft_.size() >= 3 && QLineF(screen, origin() + draft_.front() * scale()).length() <= 8) {
            finishContour();
        } else if (!draft_.contains(point)) {
            draft_.append(point);
            if (first)
                emit contourEditStarted(contourTarget_);
            updateContourDraft();
        }
        return true;
    }
    if (drawReady_ || moveReady_ || !visible(selected_))
        return false;

    // Direct signal handlers can switch to manual review and replace boxes_.
    const int index = selected_;
    const auto rings = boxes_.at(index).contour;
    if (modifiers.testFlag(Qt::ControlModifier)) {
        double best = 7 / scale();
        int ring = -1, edge = -1;
        QPointF inserted;
        for (int r = 0; r < rings.size(); ++r) {
            for (int i = 0; i < rings[r].size(); ++i) {
                const auto a = rings[r][i];
                const auto segment = rings[r][(i + 1) % rings[r].size()] - a;
                const double along = QPointF::dotProduct(point - a, segment) / QPointF::dotProduct(segment, segment);
                if (along <= 0 || along >= 1)
                    continue;
                const auto projected = a + along * segment;
                const double distance = QLineF(point, projected).length();
                if (distance <= best) {
                    best = distance;
                    ring = r;
                    edge = i;
                    inserted = projected;
                }
            }
        }
        if (ring < 0)
            return !rings.isEmpty();
        emit contourEditStarted(index);
        if (selected_ != index || !visible(index) || boxes_.at(index).contour != rings)
            return true;
        auto changed = rings;
        changed[ring].insert(edge + 1, inserted);
        applyContour(selected_, changed);
        return true;
    }
    const auto [ring, vertex] = vertexAt(screen);
    if (ring < 0)
        return false;
    ring_ = ring;
    vertex_ = vertex;
    start_ = screen;
    contourPreview_ = rings;
    emit contourEditStarted(selected_);
    return true;
}

bool Canvas::contourContextMenu(QContextMenuEvent *event)
{
    if (editingContour())
        return true;
    const auto [ring, vertex] = vertexAt(event->pos());
    if (ring < 0 || event->reason() == QContextMenuEvent::Keyboard)
        return false;
    QMenu menu(this);
    auto *remove = menu.addAction(L::tr("Delete Vertex"));
    const int index = selected_;
    const auto original = boxes_.at(index).contour;
    remove->setEnabled(original[ring].size() > 3);
    auto *removeRing = original.size() > 1 ? menu.addAction(L::tr("Delete This Ring")) : nullptr;
    const auto action = menu.exec(event->globalPos());
    if (action && visible(index) && boxes_.at(index).contour == original) {
        emit contourEditStarted(index);
        if (selected_ != index || !visible(index) || boxes_.at(index).contour != original)
            return true;
        auto changed = original;
        if (action == removeRing)
            changed.removeAt(ring);
        else
            changed[ring].removeAt(vertex);
        applyContour(index, changed);
    }
    return true;
}

void Canvas::paintContours(QPainter &painter) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const QTransform transform = QTransform::fromTranslate(origin().x(), origin().y()).scale(scale(), scale());
    for (int i = 0; i < boxes_.size(); ++i) {
        if (!visible(i) || boxes_.at(i).contour.isEmpty())
            continue;
        const auto &rings = i == selected_ && vertex_ >= 0 ? contourPreview_ : boxes_.at(i).contour;
        auto fill = colors_.at(i);
        fill.setAlpha(i == selected_ ? 86 : 55);
        painter.setPen(QPen(colors_.at(i), i == selected_ ? 2 : 1,
                            boxes_.at(i).contourApproved && vertex_ < 0 ? Qt::SolidLine : Qt::DashLine));
        painter.setBrush(fill);
        if (contourDrawing_ && i == contourTarget_)
            painter.setOpacity(0.45);
        painter.drawPath(transform.map(contourPath(rings)));
        painter.setOpacity(1);
        if (i != selected_ || contourDrawing_ || drawReady_ || moveReady_)
            continue;
        painter.setPen(QPen(QColor("#222536"), 1));
        painter.setBrush(Qt::white);
        for (const auto &ring : rings) {
            for (const auto &point : ring)
                painter.drawEllipse(transform.map(point), 2.5, 2.5);
        }
    }
    if (contourDrawing_ && !draft_.isEmpty()) {
        const auto line = transform.map(draft_);
        painter.setPen(QPen(brush_, 2));
        painter.drawPolyline(line);
        if (draftConflicts_.isEmpty() && contourPointer_ && onImage(*contourPointer_)) {
            painter.setPen(QPen(brush_, 1.5, Qt::DashLine));
            painter.drawLine(line.back(), *contourPointer_);
        }
        painter.setPen(QPen(QColor("#ff6849"), 3));
        for (const auto &edge : draftConflicts_)
            painter.drawLine(transform.map(edge));
        painter.setPen(QPen(Qt::white, 1.3));
        painter.setBrush(brush_);
        for (const auto &point : line)
            painter.drawEllipse(point, 3.4, 3.4);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(line.front(), 6, 6);
    }
    painter.restore();
}
