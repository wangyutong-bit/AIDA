#pragma once

#include "folder.h"
#include "inference.h"
#include "palette.h"

#include <QMainWindow>

class QAction;
class Canvas;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPushButton;
class QComboBox;
class QStackedWidget;
class Welcome;

class Window : public QMainWindow {
    Q_OBJECT

public:
    explicit Window(const QString &configPath = {});

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    using VisionAction = Inference::Action;

    void setLanguage(const QString &code);
    void setupWorkspace(QWidget *root, QAction *openImage, QAction *openFolder);
    QWidget *createInspector();
    void connectReview(QMenu *editMenu);
    void connectVision();
    void dismissWelcome();
    void saveInterface();
    void openTask(bool batch);
    void stepImage(int offset);
    void showImage(const QString &path, const QImage &image);
    void showFrame();
    void retryImage();
    void manual();
    void editApi();
    void applyProfile();
    void run(VisionAction action);
    bool hasTarget() const;
    void runTargetOrRetry();
    void select(int index);
    void refresh();
    void syncAnnotations();
    void syncSelection();
    void syncChoices();
    void syncRun();
    void editLabel();
    QString pickLabel(const QString &title, const QString &initial);
    void addBox(const QRectF &bounds);
    void setupContour(QWidget *panel);
    void syncContour();
    void generateContour();
    void invalidateContour(int index = -1);
    void changeContour(int index, const QList<QPolygonF> &rings);
    void exportContours(DatasetFormat format);
    bool confirmSkipped(const QStringList &instances, bool allowSkip);
    bool canSave() const;
    bool canAdvance() const;
    bool writeCurrent();
    void saveCurrent();
    void saveEdit();
    bool discardChanges();
    Session &doc() { return task_.current().session; }
    const Session &doc() const { return task_.current().session; }

    VisionClient vision_;
    Language language_;
    ReviewTask task_;
    Inference inference_{task_, vision_};
    Output output_;
    Palette palette_;
    QImage image_;
    quint64 imageSerial_ = 0;
    BackgroundJob exportJob_;
    bool advanceAfterSave_ = false;
    bool askingForConfig_ = false;
    Notice frameError_;
    Canvas *canvas_;
    QStackedWidget *work_;
    QWidget *tools_;
    QWidget *navigation_;
    Welcome *welcome_ = nullptr;
    QLabel *configAlert_;
    bool firstShow_ = true;
    QLabel *fileInfo_;
    QLabel *progress_;
    QLabel *savedProgress_;
    QLabel *visionStatus_;
    QLabel *instructionLabel_;
    QLabel *count_;
    QLabel *emptyReview_;
    QLineEdit *prompt_;
    QComboBox *suggestions_;
    QListWidget *list_;
    QPushButton *previous_;
    QPushButton *next_;
    QPushButton *scan_;
    QPushButton *generate_;
    QPushButton *manual_;
    QPushButton *visionErrorButton_;
    QAction *rename_;
    QAction *remove_;
    QAction *approve_;
    QAction *move_;
    QPushButton *approveAll_;
    QPushButton *save_;
    QWidget *contourTools_;
    QPushButton *drawContour_;
    QPushButton *cancelContour_;
    QPushButton *generateContour_;
    QPushButton *approveContour_;
    QPushButton *exportContour_;
    QLabel *contourStatus_;
};
