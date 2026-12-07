#pragma once

#include <QMessageBox>
#include <QPushButton>
#include <functional>

class QBoxLayout;
class QLabel;
class QPainter;

namespace Ui {
class KeyboardFocus {
public:
    void handle(const QEvent *event);
    bool visible(const QWidget &widget) const;

private:
    bool fromKeyboard_ = false;
};

class Button : public QPushButton {
public:
    explicit Button(const QString &text, QWidget *parent = nullptr);

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    bool showsKeyboardFocus() const { return focus_.visible(*this); }

private:
    KeyboardFocus focus_;
};

void paintFocus(QPainter &painter, const QRectF &area, bool onAccent = false);
QString style();
QWidget *wordmark(QSize bounds = QSize(76, 24));
QIcon openIcon(bool folder);
void onLanguage(QWidget *widget, std::function<void()> update);
QPushButton *button(const QString &title, QBoxLayout *layout, const char *name = nullptr);
QLabel *text(const QString &value, const char *name);
QLabel *filename();
void notify(QWidget *parent, QMessageBox::Icon icon, const QString &title,
            const QString &detail = {}, const QString &diagnostic = {});
}
