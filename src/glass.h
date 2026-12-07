#pragma once

#include "ui.h"

#include <QVariantAnimation>

class QPainter;

namespace Glass {

enum class Material { Clear, Purple, Popup };

bool motionEnabled();
void paintWelcomeBackdrop(QPainter &painter, const QRectF &area, QPointF anchor);
void paintSurface(QPainter &painter, const QRectF &area, Material material,
                  bool enabled = true, qreal interaction = 0, QPointF light = {},
                  const QPointF *backdropAnchor = nullptr, bool opensUp = false);

class Button : public Ui::Button {
public:
    explicit Button(const QString &text, QWidget *parent = nullptr, Material material = Material::Clear);
    void sampleWelcomeBackdrop();

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void paintGlass(QPainter &painter) const;

private:
    void animateTo(qreal target, bool release = false);

    QVariantAnimation motion_;
    Material material_;
    QPointF pointer_;
    qreal interaction_ = 0;
    bool hovered_ = false;
    bool sampleWelcome_ = false;
};

}
