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
    void scrollBar();
    void aiConfig();
    void aiConfigMigration();
    void aiConfigErrors();
    void aiConfigPrefetch();
    void welcome();
    void languageDuringReview();
    void nestedBoxes();
    void canvasGestures();

private:
    bool setup(MockVision &server);
    QTemporaryDir settings_;
    QString configPath_;
};
