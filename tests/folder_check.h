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
    void deepSeekVisionModel();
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
    void contourGeometry();
    void annotationModes_data();
    void annotationModes();
    void singleClassOrder();
    void manualContours();
    void manualContourAfterDetectionFailure();
    void restoredFirstContour();
    void automaticContours();
    void realContours();
    void whiteWorkspace();
    void selectionUpdates();
    void protocolCoordinates();
    void cancelEncoding();
    void reentrantInsertion();
    void contourNavigation();

private:
    bool setup(MockVision &server);
    QTemporaryDir settings_;
    QString configPath_;
};
