#pragma once

#include "annotation.h"

#include <QColor>
#include <QImage>
#include <QLineF>
#include <QVector>
#include <QWidget>

#include <array>
#include <optional>

class Canvas : public QWidget {
    Q_OBJECT

public:
    explicit Canvas(QWidget *parent = nullptr);
    void setImage(const QImage &image, bool showContours = true);
    void setBoxes(const QVector<Annotation> &boxes, const QVector<QColor> &colors,
                  const QString &category, int selected, QColor brush);
    void setSelection(int index);
    void moveSelected();
    bool armDrawing();
    bool armContour();
    void finishContour();
    bool contourKey(int key);
    bool drawingContour() const { return contourDrawing_; }
    bool contourHasPoints() const { return !draft_.isEmpty(); }
    bool editingContour() const { return contourDrawing_ || vertex_ >= 0; }
    bool cancelGesture();
    void fit();

signals:
    void selected(int index);
    void boxDrawn(const QRectF &bounds);
    void boxMoved(int index, const QRectF &bounds);
    void editRequested(int index, const QPoint &globalPos);
    void contourEditStarted(int index);
    void contourChanged(int index, const QList<QPolygonF> &contour);
    void contourMessage(const QString &message);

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
    bool pressContour(const QPointF &screen, Qt::KeyboardModifiers modifiers);
    bool contourContextMenu(QContextMenuEvent *event);
    void updateContourDraft();
    void paintContours(QPainter &painter) const;
    bool applyContour(int index, const QList<QPolygonF> &rings);
    QPair<int, int> vertexAt(const QPointF &screen) const;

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
    bool showContours_ = true;
    bool contourDrawing_ = false;
    int contourTarget_ = -1;
    QPolygonF draft_;
    QList<QLineF> draftConflicts_;
    QList<QPolygonF> contourPreview_;
    int ring_ = -1;
    int vertex_ = -1;
    std::optional<QPointF> contourPointer_;
};

