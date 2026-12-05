#pragma once

#include <QMessageBox>

class QBoxLayout;
class QLabel;
class QPushButton;

namespace Ui {
QString style();
QWidget *wordmark();
QPushButton *button(const QString &title, QBoxLayout *layout, const char *name = nullptr);
QLabel *text(const QString &value, const char *name);
void notify(QWidget *parent, QMessageBox::Icon icon, const QString &title,
            const QString &detail = {}, const QString &diagnostic = {});
}
