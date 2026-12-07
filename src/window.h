#pragma once

#include "annotation.h"
#include "dataset.h"
#include "folder.h"
#include "palette.h"
#include "session.h"
#include "vision.h"

#include <QMainWindow>

template<class T> class QFutureWatcher;

class QAction;
class Canvas;
class QLabel;
class QLineEdit;
class QListWidget;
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
    enum class VisionAction { Categories, TargetBoxes, AutomaticBoxes };
    struct PreparedFrame {
        QByteArray pixels;
        VisionInput input;
    };

    void setLanguage(const QString &code);
    void connectVision();
    void dismissWelcome();
    void saveInterface();
    void openTask(bool batch);
    void stepImage(int offset);
    void showImage(const QString &path, const QImage &image);
    void showFrame();
    void queueFolder();
    void cancelJob();
    void folderDone(bool current);
    void retryImage();
    void manual();
    void editApi();
    void applyProfile();
    void run(VisionAction action);
    bool hasTarget() const;
    void runTargetOrRetry();
    void sendSingle(VisionAction action, const QString &instruction, const QString &category);
    void protectEdit(const QRectF &bounds);
    void select(int index);
    void refresh();
    void syncChoices();
    void syncRun();
    void editLabel();
    QString pickLabel(const QString &title, const QString &initial);
    void addBox(const QRectF &bounds);
    Folder::State visionState() const;
    bool waiting() const;
    bool canSave() const;
    bool canAdvance() const;
    bool writeCurrent();
    void saveCurrent();
    void saveEdit();
    bool discardChanges();
    Session &doc() { return folder_.active() ? folder_.current().session : single_; }
    const Session &doc() const { return folder_.active() ? folder_.current().session : single_; }

    VisionClient vision_;
    Language language_;
    Folder folder_;
    Session single_;
    Output output_;
    Palette palette_;
    QFutureWatcher<PreparedFrame> *prepare_ = nullptr;
    QImage image_;
    QString imagePath_;
    quint64 imageSerial_ = 0;
    bool busy_ = false;
    bool askingForConfig_ = false;
    Folder::State singleState_ = Folder::State::Idle;
    VisionAction visionAction_ = VisionAction::TargetBoxes;
    Notice visionError_;
    QString visionDetails_;
    Notice frameError_;
    QVector<QRectF> singleEdits_;
    QString requestedCategory_;
    QString sentInstruction_;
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
};
