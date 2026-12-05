#pragma once

#include "annotation.h"
#include "dataset.h"
#include "vision.h"

#include <QMainWindow>

class Canvas;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QComboBox;

class Window : public QMainWindow {
    Q_OBJECT

public:
    Window();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void openImage();
    void configureVision();
    void requestVision(bool suggestions);
    void select(int index);
    void refresh();
    void message(const QString &text);
    void editLabel();
    void addBox(const QRectF &bounds);
    void exportTo(DatasetFormat format);
    bool discardChanges();

    VisionClient vision_;
    QImage image_;
    QString imagePath_;
    QVector<Annotation> boxes_;
    int selected_ = -1;
    bool busy_ = false;
    bool emptyConfirmed_ = false;
    bool dirty_ = false;
    Canvas *canvas_;
    QLabel *fileInfo_;
    QLabel *modelInfo_;
    QLabel *status_;
    QLabel *count_;
    QLineEdit *prompt_;
    QComboBox *suggestions_;
    QListWidget *list_;
    QPushButton *draw_;
    QPushButton *scan_;
    QPushButton *generate_;
    QPushButton *cancel_;
    QPushButton *rename_;
    QPushButton *remove_;
    QPushButton *approve_;
    QPushButton *approveAll_;
    QPushButton *yolo_;
    QPushButton *coco_;
};
