#pragma once

#include "glass.h"

#include <QComboBox>
#include <QMenu>

class QFrame;
class QListView;

class Combo : public QComboBox {
public:
    explicit Combo(QWidget *parent = nullptr);
    void showPopup() override;
    void hidePopup() override;

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void choose(const QModelIndex &index);
    QFrame *panel_;
    QListView *list_;
    Ui::KeyboardFocus focus_;
};

class DropMenu : public QMenu {
public:
    explicit DropMenu(QWidget *parent);
    void showFromKeyboard() { keyboardOpening_ = true; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void initStyleOption(QStyleOptionMenuItem *option, const QAction *action) const override;

private:
    QVariantAnimation reveal_;
    QPoint popupTarget_;
    int travel_ = 0;
    bool opensUp_ = false;
    bool keyboardOpening_ = false;
};

class MenuButton : public Glass::Button {
public:
    explicit MenuButton(const QString &text, QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
};
