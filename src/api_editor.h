#pragma once

#include "vision.h"

#include <QDialog>

class Combo;
class QLabel;
class QLineEdit;

class ApiEditor : public QDialog {
public:
    ApiEditor(VisionClient &vision, const VisionProfile &profile, QWidget *parent);

private:
    VisionProvider provider() const;
    void showKeyHint();
    void save();

    VisionClient &vision_;
    const VisionProfile profile_;
    const bool storedKey_;
    Combo *provider_;
    QLineEdit *name_;
    QLineEdit *url_;
    QLineEdit *model_ = nullptr;
    QLineEdit *key_;
    QLabel *error_;
};
