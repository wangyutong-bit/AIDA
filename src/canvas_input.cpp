#include "canvas.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QWindow>

#include <cmath>
#include <utility>

bool Canvas::onImage(const QPointF &screen) const
{
    return !image_.isNull() && QRectF(rect()).contains(screen)
        && screenRect(QRectF(QPointF(), QSizeF(image_.size()))).contains(screen);
}

void Canvas::updateCursor(const QPointF &screen)
{
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (drag_ == Drag::Pan) {
        shape = Qt::ClosedHandCursor;
    } else if (drag_ == Drag::Move
               || (moveReady_ && onImage(screen) && visible(selected_)
                   && boxes_.at(selected_).bounds.contains(imagePoint(screen)))) {
        shape = Qt::SizeAllCursor;
    } else if (onImage(screen)) {
        shape = Qt::CrossCursor;
    }
    // The native window can reset its cursor across popups or focus switches while
    // the canvas still has the previous shape stored.
    const auto *native = window()->windowHandle();
    const bool reset = underMouse() && native && !QApplication::activePopupWidget()
        && native->cursor().shape() != shape;
    if (cursor().shape() != shape || reset)
        setCursor(shape);
}

void Canvas::moveSelected()
{
    if (!visible(selected_))
        return;
    cancelGesture();
    drawReady_ = false;
    moveReady_ = true;
    setFocus();
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
}

bool Canvas::armDrawing()
{
    if (image_.isNull() || drag_ != Drag::None)
        return false;
    cancelGesture();
    moveReady_ = false;
    drawReady_ = true;
    setFocus();
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
    return true;
}

bool Canvas::cancelGesture()
{
    if (drag_ == Drag::None && !moveReady_ && !drawReady_ && !editingContour())
        return false;
    const bool wasContour = editingContour();
    drag_ = Drag::None;
    moveReady_ = false;
    drawReady_ = false;
    preview_ = {};
    contourDrawing_ = false;
    contourTarget_ = ring_ = vertex_ = -1;
    draft_.clear();
    draftConflicts_.clear();
    contourPointer_.reset();
    contourPreview_.clear();
    if (wasContour)
        emit contourMessage({});
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
    return true;
}

void Canvas::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    updateCursor(event->position());
}

void Canvas::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    updateCursor(QPointF(-1, -1));
    if (contourPointer_) {
        contourPointer_.reset();
        update();
    }
}

bool Canvas::startResize(const QPointF &screen, int hitBox)
{
    if (!visible(selected_))
        return false;
    const auto &bounds = boxes_.at(selected_).bounds;
    if (hitBox >= 0 && hitBox != selected_ && bounds != boxes_.at(hitBox).bounds
        && bounds.contains(boxes_.at(hitBox).bounds))
        return false;
    const auto vertices = corners(bounds);
    const auto handles = corners(screenRect(bounds));
    for (int i = 0; i < 4; ++i) {
        if (QLineF(handles[i], screen).length() <= 8) {
            anchor_ = vertices[(i + 2) % 4];
            preview_ = source_ = bounds;
            drag_ = Drag::Resize;
            return true;
        }
    }
    return false;
}

void Canvas::mousePressEvent(QMouseEvent *event)
{
    if (image_.isNull() || drag_ != Drag::None || vertex_ >= 0)
        return;
    const auto screen = event->position();
    if (event->button() == Qt::MiddleButton) {
        drag_ = Drag::Pan;
        start_ = screen - pan_;
        updateCursor(screen);
        return;
    }
    if (event->button() != Qt::LeftButton || !onImage(screen))
        return;

    setFocus();
    if (showContours_ && pressContour(screen, event->modifiers()))
        return;
    start_ = clamp(imagePoint(screen));
    const bool explicitMove = moveReady_ && visible(selected_) && boxes_.at(selected_).bounds.contains(start_);
    moveReady_ = false;
    const int target = drawReady_ ? -1 : explicitMove ? selected_ : hit(start_);
    const bool resize = !drawReady_ && !explicitMove && startResize(screen, target);
    if (!resize) {
        if (target >= 0) {
            selected_ = target;
            preview_ = source_ = boxes_.at(target).bounds;
            moveStarted_ = false;
            drag_ = Drag::Move;
            emit selected(target);
        } else {
            preview_ = QRectF(start_, start_);
            drag_ = Drag::Draw;
        }
    }
    updateCursor(screen);
    update();
}

void Canvas::mouseMoveEvent(QMouseEvent *event)
{
    const auto screen = event->position();
    updateCursor(screen);
    const auto point = imagePoint(screen);
    if (vertex_ >= 0) {
        contourPreview_[ring_][vertex_] = clamp(boxes_.at(selected_).contour[ring_][vertex_] + (screen - start_) / scale());
        update();
        return;
    }
    if (contourDrawing_) {
        contourPointer_ = screen;
        update();
    }
    switch (drag_) {
    case Drag::None:
        return;
    case Drag::Pan:
        pan_ = screen - start_;
        break;
    case Drag::Draw:
        preview_ = QRectF(start_, clamp(point)).normalized();
        break;
    case Drag::Resize:
        preview_ = QRectF(anchor_, clamp(point)).normalized();
        break;
    case Drag::Move: {
        if (!moveStarted_) {
            if ((screen - (origin() + start_ * scale())).manhattanLength() < QApplication::startDragDistance())
                return;
            moveStarted_ = true;
        }
        const auto moved = source_.translated(point - start_);
        preview_.moveTopLeft({qBound(0.0, moved.left(), image_.width() - source_.width()),
                              qBound(0.0, moved.top(), image_.height() - source_.height())});
        break;
    }
    }
    update();
}

void Canvas::mouseReleaseEvent(QMouseEvent *event)
{
    const auto screen = event->position();
    if (vertex_ >= 0 && event->button() == Qt::LeftButton) {
        mouseMoveEvent(event);
        const auto rings = std::exchange(contourPreview_, {});
        vertex_ = ring_ = -1;
        applyContour(selected_, rings);
        update();
        return;
    }
    if (drag_ == Drag::Pan && event->button() == Qt::MiddleButton) {
        drag_ = Drag::None;
        updateCursor(screen);
        return;
    }
    if (event->button() != Qt::LeftButton || drag_ == Drag::None || drag_ == Drag::Pan)
        return;

    mouseMoveEvent(event);
    const auto completed = drag_;
    const auto bounds = preview_;
    drag_ = Drag::None;
    preview_ = {};
    updateCursor(screen);
    update();
    const bool valid = bounds.width() >= 1 && bounds.height() >= 1;
    if (completed == Drag::Draw) {
        const auto pixels = screenRect(bounds);
        if ((screen - (origin() + start_ * scale())).manhattanLength() < QApplication::startDragDistance()) {
            if (!drawReady_)
                emit selected(hit(start_));
        } else if (valid && pixels.width() >= 4 && pixels.height() >= 4) {
            drawReady_ = false;
            emit boxDrawn(bounds);
        }
    } else if (valid && bounds != source_) {
        emit boxMoved(selected_, bounds);
    }
}

void Canvas::wheelEvent(QWheelEvent *event)
{
    if (image_.isNull() || drag_ != Drag::None || vertex_ >= 0)
        return;
    const auto screen = event->position();
    const QPointF anchor = imagePoint(screen);
    zoom_ = qBound(0.3, zoom_ * std::pow(1.2, event->angleDelta().y() / 120.0), 20.0);
    pan_ += screen - (origin() + anchor * scale());
    event->accept();
    updateCursor(screen);
    update();
}

void Canvas::contextMenuEvent(QContextMenuEvent *event)
{
    if (showContours_ && contourContextMenu(event))
        return;
    const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
    const int index = keyboard ? selected_ : hit(imagePoint(event->pos()));
    if (drag_ != Drag::None || !visible(index)) {
        event->ignore();
        return;
    }
    setFocus(Qt::PopupFocusReason);
    const auto pos = keyboard ? mapToGlobal(screenRect(boxes_.at(index).bounds).center().toPoint()) : event->globalPos();
    emit editRequested(index, pos);
    event->accept();
}
