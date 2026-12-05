#pragma once

#include "annotation.h"

#include <QImage>
#include <QVector>
#include <QWidget>

class Canvas : public QWidget {
    Q_OBJECT

public:
    explicit Canvas(QWidget *parent = nullptr);
    void setImage(const QImage &image);
    void setBoxes(const QVector<Annotation> &boxes, int selected);
    void setDrawMode(bool active);
    void fit();

signals:
    void selected(int index);
    void boxDrawn(const QRectF &bounds);
    void boxMoved(int index, const QRectF &bounds);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    enum class Drag { None, Draw, Move, Resize, Pan };
    double scale() const;
    QPointF origin() const;
    QPointF imagePoint(const QPointF &screen) const;
    QPointF clamp(const QPointF &point) const;
    QRectF screenRect(const QRectF &rect) const;
    int hit(const QPointF &point) const;

    QImage image_;
    QVector<Annotation> boxes_;
    int selected_ = -1;
    bool drawMode_ = false;
    double zoom_ = 1.0;
    QPointF pan_;
    Drag drag_ = Drag::None;
    QPointF start_;
    QPointF anchor_;
    QRectF source_;
    QRectF preview_;
};

