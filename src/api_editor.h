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
    VisionApi api() const;
    void showApi(VisionApi api);
    void showHints();
    void save();

    VisionClient &vision_;
    const VisionProfile profile_;
    const bool storedKey_;
    Combo *provider_;
    Combo *api_;
    QLineEdit *name_;
    QLineEdit *url_;
    QLineEdit *model_;
    QLineEdit *key_;
    QLabel *modelHint_;
    QLabel *error_;
};
