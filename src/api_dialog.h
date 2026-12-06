#pragma once

#include "vision.h"

#include <QDialog>

class QLabel;
class QScrollArea;

class ApiDialog : public QDialog {
public:
    ApiDialog(VisionClient &vision, QWidget *parent);

private:
    QWidget *row(const VisionProfile &profile);
    void rebuild();
    void edit(const VisionProfile &profile = {});
    void remove(const VisionProfile &profile);
    void finish(const QString &error);

    VisionClient &vision_;
    QScrollArea *scroll_;
    QLabel *error_;
};
