#pragma once

#include <QObject>
#include <QTemporaryDir>

class MockVision;

class FolderCheck : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void classList();
    void workflow_data();
    void workflow();
    void replacement();
    void single();
    void resume_data();
    void resume();
    void resumeCollision();
    void resumeSourceIdentity();
    void legacySourceConfirmation();
    void orphanedCoco();
    void prefetchChangedImage();
    void unreadableImage();
    void repairEmptyTask();
    void singleRetryAndEdit();
    void scrollBar();
    void aiConfig();
    void newCustomProfile_data();
    void newCustomProfile();
    void aiConfigMigration();
    void aiConfigErrors();
    void aiConfigPrefetch();
    void welcome();
    void languageDuringReview();
    void nestedBoxes();
    void canvasGestures();
    void canvasOverlap();
    void canvasDragBox();
    void drawBoxShortcut();

private:
    bool setup(MockVision &server);
    QTemporaryDir settings_;
    QString configPath_;
};
