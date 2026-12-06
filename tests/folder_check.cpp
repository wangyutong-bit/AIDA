#include "folder_check.h"
#include "mock_vision.h"
#include "window_driver.h"

#include "../src/canvas.h"
#include "../src/window.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QLockFile>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUuid>

#include <cstdlib>

namespace {
using namespace Driver;
const QStringList classes{"Person", "car", "traffic light", "van_2", "road-sign"};
const QString input = QStringLiteral(" Person\ncar\ntraffic light\nPERSON\n\nvan_2\nroad-sign ");

QJsonObject box(const QString &label, int left, int top = 100)
{
    return QJsonObject{{"label", label}, {"bbox_2d", QJsonArray{left, top, left + 140, top + 240}}};
}

void saveKey(Canvas *canvas)
{
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
}
}

void FolderCheck::initTestCase()
{
    QVERIFY(settings_.isValid());
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setStyle(QStringLiteral("Fusion"));
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
    QCoreApplication::setOrganizationName(QStringLiteral("AIDA-Folder-Checks"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_.path());
}

bool FolderCheck::setup(MockVision &server)
{
    QSettings().clear();
    if (!server.listen())
        return false;
    configPath_ = settings_.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + ".json");
    VisionClient client(nullptr, configPath_);
    if (!client.saveProfile({{}, "Folder fixture", {VisionProvider::Compatible, server.url(), "fixture"}},
                            "fixture-key").isEmpty())
        return false;
    return client.activateProfile(client.profiles().front().id).isEmpty();
}

void FolderCheck::classList()
{
    QCOMPARE(Folder::parseClasses(input), classes);
    QVERIFY(Folder::parseClasses(QStringLiteral("\n \n")).isEmpty());
    QVERIFY(Folder::parseClasses(QStringLiteral("123 -_\ncar")).isEmpty());
    QVERIFY(Folder::parseClasses(QStringLiteral("people\n小汽车")).isEmpty());
}

void FolderCheck::workflow_data()
{
    QTest::addColumn<QString>("format");
    QTest::newRow("YOLO") << QStringLiteral("YOLO");
    QTest::newRow("COCO") << QStringLiteral("COCO");
}

void FolderCheck::workflow()
{
    QFETCH(QString, format);
    const bool yolo = format == QStringLiteral("YOLO");
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const QDir output(dir.filePath("output"));
    QVERIFY(dir.isValid() && fixture(photos, {21, 10, 2, 1}) && QDir().mkpath(output.path()));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, photos, output.path(), format, input, CancelAt::None, true));
    auto *canvas = window.findChild<Canvas *>();
    auto *list = window.findChild<QListWidget *>("annotations");
    auto *status = window.findChild<QLabel *>("visionStatus");
    auto *progress = window.findChild<QLabel *>("imageProgress");
    auto *saved = window.findChild<QLabel *>("saveProgress");
    auto *next = window.findChild<QPushButton *>("nextImage");
    auto *approve = window.findChild<QPushButton *>("approveAll");
    auto *save = window.findChild<QPushButton *>("saveImage");
    auto *choices = window.findChild<QComboBox *>("suggestions");
    QTRY_COMPARE(server.images(), (QList<int>{1}));
    QVERIFY(server.requests()[0].prompt.contains(QStringLiteral("[\"Person\",\"car\",\"traffic light\",\"van_2\",\"road-sign\"]")));
    QCOMPARE(status->text(), QStringLiteral("识别中"));
    const bool prematureEmpty = approve->isVisible() && approve->isEnabled();
    if (prematureEmpty)
        approve->click();
    QVERIFY(!next->isEnabled());
    QTest::keyClick(canvas, Qt::Key_Right);
    QCOMPARE(progress->text(), QStringLiteral("1 / 4"));
    QVERIFY(!save->isEnabled());
    server.reply(0, {box("Car", 90), box("person", 360), box("bicycle", 650), box("object", 800)});
    QTRY_COMPARE(server.images(), (QList<int>{1, 2}));
    QVERIFY2(!prematureEmpty && list->count() == 2, "A delayed car must survive the empty review gate");
    QVERIFY(list->item(0)->text().contains(QStringLiteral("car  ·  待审核")));

    choices->setCurrentIndex(choices->findText(QStringLiteral("car")));
    approve->click();
    QVERIFY(!save->isEnabled());
    saveKey(canvas);
    QVERIFY(records(output, format, "1").isEmpty());
    choices->setCurrentIndex(0);
    approve->click();
    QVERIFY(!next->isEnabled());
    if (yolo) {
        server.reply(1, {box("car", 500)});
        QTest::qWait(180);
        QCOMPARE(server.images(), (QList<int>{1, 2}));
    }
    saveKey(canvas);
    QTRY_COMPARE(saved->text(), QStringLiteral("已保存 1 / 4"));
    QCOMPARE(progress->text(), QStringLiteral("2 / 4"));
    const auto first = records(output, format, "1");
    QVERIFY(yolo ? first.startsWith("1 ") : first.contains("\"category_id\":2"));
    const auto imageFiles = QDir(output.filePath("images")).entryList(QDir::Files);
    saveKey(canvas);
    QTest::qWait(160);
    QCOMPARE(records(output, format, "1"), first);
    QCOMPARE(QDir(output.filePath("images")).entryList(QDir::Files), imageFiles);

    if (yolo) {
        QCOMPARE(list->count(), 1);
    } else {
        QCOMPARE(status->text(), QStringLiteral("识别中"));
        QCOMPARE(server.images(), (QList<int>{1, 2}));
        server.reply(1, {box("car", 500)});
        QTRY_COMPARE(list->count(), 1);
    }
    QCOMPARE(progress->text(), QStringLiteral("2 / 4"));
    QTRY_COMPARE(server.images(), (QList<int>{1, 2, 10}));
    server.fail(2);
    QTest::qWait(130);
    QCOMPARE(status->text(), QStringLiteral("识别完成"));
    approve->click();
    saveKey(canvas);
    QTRY_COMPARE(saved->text(), QStringLiteral("已保存 2 / 4"));
    const auto second = records(output, format, "2");
    QVERIFY(yolo ? second.startsWith("1 ") : second.contains("\"category_id\":2"));
    QCOMPARE(progress->text(), QStringLiteral("3 / 4"));
    QTRY_COMPARE(status->text(), QStringLiteral("识别失败"));
    QVERIFY(window.findChild<QPushButton *>("drawBox")->isEnabled());
    auto *retry = window.findChild<QPushButton *>("primary");
    QCOMPARE(retry->text(), QStringLiteral("重试识别"));
    retry->click();
    QTRY_COMPARE(server.images().count(10), 2);
    const int retried = server.images().lastIndexOf(10);
    QVERIFY(!approve->isVisible());
    window.findChild<QPushButton *>("manualReview")->click();
    QCOMPARE(status->text(), QStringLiteral("手工审核"));
    approve->click();
    server.reply(retried, {box("car", 520)});
    QTRY_COMPARE(server.images().last(), 21);
    QCOMPARE(list->count(), 0);
    saveKey(canvas);
    QTRY_COMPARE(saved->text(), QStringLiteral("已保存 3 / 4"));
    QCOMPARE(records(output, format, "10"), yolo ? QByteArray{} : QByteArray("[]"));
    QVERIFY(!yolo || output.exists("labels/10.txt"));

    QCOMPARE(progress->text(), QStringLiteral("4 / 4"));
    server.reply(server.images().lastIndexOf(21), {});
    QTRY_COMPARE(status->text(), QStringLiteral("识别完成 · 0 个候选框"));
    QVERIFY(!save->isEnabled());
    approve->click();
    saveKey(canvas);
    QTRY_COMPARE(saved->text(), QStringLiteral("已保存 4 / 4"));
    QCOMPARE(progress->text(), QStringLiteral("4 / 4"));

    for (int i = 0; i < 3; ++i)
        QTest::keyClick(canvas, Qt::Key_Left);
    QCOMPARE(progress->text(), QStringLiteral("1 / 4"));
    list->setCurrentRow(0);
    auto *edit = window.findChild<QMenu *>("boxMenu");
    QVERIFY(edit);
    auto *rename = action(edit, QStringLiteral("修改类别"));
    QVERIFY(pickClass(window, classes, QStringLiteral("traffic light"), [&] { rename->trigger(); }));
    QTest::keyClick(canvas, Qt::Key_Right);
    QCOMPARE(progress->text(), QStringLiteral("1 / 4"));
    QVERIFY(save->isEnabled());

    QLockFile lock(output.filePath(".aida-save.lock"));
    QVERIFY(lock.tryLock(0));
    bool failed = false;
    QTimer closeError;
    connect(&closeError, &QTimer::timeout, this, [&] {
        if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            failed = message->windowTitle() == QStringLiteral("保存失败");
            message->accept();
        }
    });
    closeError.start(10);
    save->click();
    QVERIFY(failed);
    closeError.stop();
    QCOMPARE(progress->text(), QStringLiteral("1 / 4"));
    QCOMPARE(records(output, format, "1"), first);
    QCOMPARE(records(output, format, "2"), second);
    QVERIFY(list->item(0)->text().contains(QStringLiteral("traffic light")));
    QVERIFY(!next->isEnabled());
    lock.unlock();
    save->click();
    QTRY_COMPARE(saved->text(), QStringLiteral("已保存 4 / 4"));
    QCOMPARE(progress->text(), QStringLiteral("2 / 4"));
    const auto revised = records(output, format, "1");
    QVERIFY(yolo ? revised.startsWith("2 ") : revised.contains("\"category_id\":3"));
    QCOMPARE(records(output, format, "2"), second);
    QCOMPARE(QDir(output.filePath("images")).entryList(QDir::Files).size(), 4);
    qInfo() << format << "delayed API request order:" << server.images();
}

void FolderCheck::replacement()
{
    QTemporaryDir dir;
    const auto first = dir.filePath("first");
    const auto second = dir.filePath("second");
    QVERIFY(dir.isValid() && fixture(first, {1, 2, 10, 21}) && fixture(second, {2}));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, first, dir.path(), "YOLO", input));
    QTRY_COMPARE(server.images(), (QList<int>{1}));
    auto *name = window.findChild<QLabel *>("filename");
    for (const auto cancel : {CancelAt::Input, CancelAt::Output, CancelAt::Setup}) {
        QVERIFY(!openTask(window, true, second, dir.path(), "COCO", "dog", cancel));
        QCOMPARE(name->text(), QStringLiteral("1.png"));
        QCOMPARE(server.images(), (QList<int>{1}));
    }
    QVERIFY(openTask(window, true, second, dir.path(), "COCO", "dog"));
    QTRY_COMPARE(server.images(), (QList<int>{1, 2}));
    server.reply(0, {box("Person", 400)});
    server.reply(1, {box("dog", 300), box("car", 500)});
    auto *list = window.findChild<QListWidget *>("annotations");
    QTRY_COMPARE(list->count(), 1);
    QVERIFY(list->item(0)->text().contains(QStringLiteral("dog")));
}

void FolderCheck::single()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid() && fixture(dir.path(), {1}));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, false, dir.filePath("1.png"), dir.path(), "YOLO"));
    QTRY_COMPARE(server.images(), (QList<int>{1}));
    auto *canvas = window.findChild<Canvas *>();
    auto *draw = window.findChild<QPushButton *>("drawBox");
    draw->click();
    draw->click();
    QCOMPARE(canvas->cursor().shape(), Qt::ArrowCursor);
    QSignalSpy drawn(canvas, &Canvas::boxDrawn);
    draw->click();
    const auto start = screenPoint(*canvas, {100, 40});
    const auto end = screenPoint(*canvas, {135, 75});
    QTest::mousePress(canvas, Qt::LeftButton, {}, start);
    QTest::mouseMove(canvas, end);
    QTest::keyClick(canvas, Qt::Key_Escape);
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, end);
    QVERIFY(!draw->isChecked() && drawn.isEmpty());
    auto *approve = window.findChild<QPushButton *>("approveAll");
    QVERIFY(!approve->isVisible());
    server.reply(0, {});
    QTRY_VERIFY(approve->isVisible());
    approve->click();
    QVERIFY(!openTask(window, false, dir.filePath("1.png"), dir.path(), "COCO", {}, CancelAt::Output));
    QVERIFY(window.findChild<QPushButton *>("saveImage")->isEnabled());
    saveKey(canvas);
    QTRY_COMPARE(window.findChild<QLabel *>("saveProgress")->text(), QStringLiteral("已保存 1 / 1"));
    const QFileInfo label(dir.filePath("labels/1.txt"));
    QVERIFY(label.isFile() && label.size() == 0);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setAttribute(Qt::AA_Use96Dpi);
    const auto args = app.arguments();
    if (args.size() == 5 && args.at(1) == QStringLiteral("--check-ai-profile")) {
        const VisionClient client(nullptr, args.at(2));
        return client.configured() && client.activeProfileId() == args.at(3) && client.config().model == args.at(4)
            ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    FolderCheck check;
    return QTest::qExec(&check, argc, argv);
}
