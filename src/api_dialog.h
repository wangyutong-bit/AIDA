#pragma once

#include "vision.h"

#include <QDialog>

class Combo;
class QFormLayout;
class QLineEdit;
class QPushButton;

class ApiDialog : public QDialog {
public:
    ApiDialog(VisionClient &vision, QWidget *parent);

private:
    VisionProvider provider() const;
    void load();
    void clearApi();
    void check();
    void save();

    VisionClient &vision_;
    const QVector<VisionProfile> profiles_;
    Combo *saved_;
    Combo *provider_;
    QLineEdit *name_;
    QLineEdit *address_;
    QLineEdit *model_;
    QLineEdit *key_;
    QPushButton *save_;
    QFormLayout *form_;
};
