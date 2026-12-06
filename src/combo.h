#pragma once

#include <QComboBox>
#include <QMenu>
#include <QPushButton>

class QFrame;
class QListView;

class Combo : public QComboBox {
public:
    explicit Combo(QWidget *parent = nullptr);
    void showPopup() override;
    void hidePopup() override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void choose(const QModelIndex &index);
    QFrame *panel_;
    QListView *list_;
};

class DropMenu : public QMenu {
public:
    explicit DropMenu(QWidget *parent);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
};

class MenuButton : public QPushButton {
public:
    explicit MenuButton(const QString &text, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};
