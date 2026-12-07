#pragma once

#include "annotation.h"

#include <QColor>
#include <QImage>
#include <QVector>
#include <QWidget>

#include <array>

class Canvas : public QWidget {
    Q_OBJECT

public:
    explicit Canvas(QWidget *parent = nullptr);
    void setImage(const QImage &image);
    void setBoxes(const QVector<Annotation> &boxes, const QVector<QColor> &colors,
                  const QString &category, int selected, QColor brush);
    void moveSelected();
    bool armDrawing();
    bool cancelGesture();
    void fit();

signals:
    void selected(int index);
    void boxDrawn(const QRectF &bounds);
    void boxMoved(int index, const QRectF &bounds);
    void editRequested(int index, const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    enum class Drag { None, Draw, Move, Resize, Pan };
    static std::array<QPointF, 4> corners(const QRectF &rect);
    double scale() const;
    QPointF origin() const;
    QPointF imagePoint(const QPointF &screen) const;
    QPointF clamp(const QPointF &point) const;
    QRectF screenRect(const QRectF &rect) const;
    bool onImage(const QPointF &screen) const;
    void updateCursor(const QPointF &screen);
    bool startResize(const QPointF &screen, int hitBox);
    int hit(const QPointF &point) const;
    bool visible(int index) const;

    QImage image_;
    QVector<Annotation> boxes_;
    QVector<QColor> colors_;
    QString category_;
    QColor brush_;
    int selected_ = -1;
    bool moveReady_ = false;
    bool drawReady_ = false;
    double zoom_ = 1.0;
    QPointF pan_;
    Drag drag_ = Drag::None;
    bool moveStarted_ = false;
    QPointF start_;
    QPointF anchor_;
    QRectF source_;
    QRectF preview_;
};

