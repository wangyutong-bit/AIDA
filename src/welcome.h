#pragma once

#include <QWidget>

class QAction;
class QGraphicsOpacityEffect;
class QSequentialAnimationGroup;
class MenuButton;

class Welcome : public QWidget {
public:
    Welcome(QAction *openImage, QAction *openFolder, QWidget *parent = nullptr);
    static bool motionEnabled();
    void start(bool animate);
    void finish();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    MenuButton *open_;
    QGraphicsOpacityEffect *hello_;
    QGraphicsOpacityEffect *wordmark_;
    QSequentialAnimationGroup *motion_;
};
