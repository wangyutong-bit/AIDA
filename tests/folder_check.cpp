#include "folder_check.h"
#include "mock_vision.h"
#include "window_driver.h"

#include "../src/canvas.h"
#include "../src/protocol.h"
#include "../src/window.h"

#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QListWidget>
#include <QLockFile>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTcpSocket>
#include <QTimer>
#include <QWindow>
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

void movePointer(Canvas &canvas, const QPoint &point, Qt::MouseButtons buttons = Qt::NoButton)
{
    QMouseEvent event(QEvent::MouseMove, point, canvas.mapToGlobal(point), Qt::NoButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&canvas, &event);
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
    if (!client.saveUi(QStringLiteral("zh_CN"), true).isEmpty())
        return false;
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

void FolderCheck::nestedBoxes()
{
    QTemporaryDir dir;
    const auto input = dir.filePath("input");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(input, {1}) && QDir().mkpath(output));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, input, output, "YOLO", "house"));
    QTRY_COMPARE(server.images(), (QList<int>{1}));

    const QList<QJsonArray> coordinates{
        {35, 0, 71, 58}, {64, 19, 110, 85}, {26, 74, 73, 141}, {133, 45, 185, 123},
        {96, 50, 147, 123}, {107, 91, 164, 158}, {26, 121, 79, 192}, {57, 103, 113, 174},
        {68, 151, 116, 212}, {26, 169, 70, 234}, {64, 187, 115, 246}, {26, 265, 63, 339},
        {50, 251, 107, 335}, {284, 135, 344, 216}, {249, 185, 320, 275}, {232, 216, 295, 280},
        {206, 107, 274, 194}, {163, 166, 248, 282}, {178, 277, 252, 379}, {130, 278, 204, 375}
    };
    QJsonArray boxes;
    for (const auto &coords : coordinates)
        boxes.append(QJsonObject{{"house", QJsonObject{{"bbox_2d", coords}}}, {"label", "house"}});
    const auto json = QJsonDocument(QJsonObject{{"objects", boxes}}).toJson(QJsonDocument::Compact);
    server.replyContent(0, QStringLiteral("```json\n%1\n```").arg(QString::fromUtf8(json)));
    auto *status = window.findChild<QLabel *>("visionStatus");
    QTRY_VERIFY(status->text() != QStringLiteral("识别中"));
    QCOMPARE(status->text(), QStringLiteral("识别完成"));
    const auto *annotations = window.findChild<QListWidget *>("annotations");
    QCOMPARE(annotations->count(), coordinates.size());
    QVERIFY(annotations->item(0)->text().contains(QStringLiteral("house  ·  待审核")));
    window.findChild<QPushButton *>("approveAll")->click();
    window.findChild<QPushButton *>("saveImage")->click();
    const auto saved = read(QDir(output).filePath("labels/1.txt")).split('\n');
    QCOMPARE(saved.size(), coordinates.size() + 1);
    QCOMPARE(saved.first(), QByteArray("0 0.05300000 0.02900000 0.03600000 0.05800000"));
    QVERIFY(server.requests().front().prompt.contains(QStringLiteral("without Markdown fences")));

    const auto wrapped = Protocol::items(QStringLiteral(
        R"({"label":"House","house":{"box_2d":[100,250,300,750]}})"), false).toArray();
    QCOMPARE(wrapped.size(), 1);
    const auto gemini = Protocol::box(wrapped.first(), QSize(240, 120), false);
    QCOMPARE(gemini.label, QStringLiteral("house"));
    QCOMPARE(gemini.bounds, QRectF(60, 12, 120, 24));
    const auto mismatched = QJsonObject{{"label", "car"}, {"house", QJsonObject{{"bbox_2d", coordinates.front()}}}};
    QVERIFY(!Protocol::box(mismatched, QSize(240, 120), false).bounds.isValid());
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
    QTRY_COMPARE(status->text(), QStringLiteral("识别完成"));
    QCOMPARE(window.findChild<QLabel *>("emptyReview")->text(), QStringLiteral("未检测到目标"));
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
    QVERIFY(!window.findChild<QPushButton *>("drawBox"));
    QSignalSpy drawn(canvas, &Canvas::boxDrawn);
    const auto start = screenPoint(*canvas, {100, 40});
    const auto end = screenPoint(*canvas, {135, 75});
    QTest::mousePress(canvas, Qt::LeftButton, {}, start);
    movePointer(*canvas, end, Qt::LeftButton);
    QTest::keyClick(canvas, Qt::Key_Escape);
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, end);
    QVERIFY(drawn.isEmpty());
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

void FolderCheck::prefetchChangedImage()
{
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    QVERIFY(dir.isValid() && fixture(photos, {1, 2}));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, photos, dir.path(), "YOLO", "car"));
    QTRY_COMPARE(server.images(), (QList<int>{1}));
    server.reply(0, {});
    QTRY_COMPARE(server.images(), (QList<int>{1, 2}));
    server.reply(1, {box("car", 100)});
    QTRY_VERIFY(!server.requests().at(1).socket);
    auto replacement = readImage(QDir(photos).filePath("2.png"));
    replacement.fill(MockVision::color(10));
    QVERIFY(replacement.save(QDir(photos).filePath("2.png")));

    auto *approve = window.findChild<QPushButton *>("approveAll");
    auto *save = window.findChild<QPushButton *>("saveImage");
    approve->click();
    save->click();
    QTRY_COMPARE(server.images(), (QList<int>{1, 2, 10}));
    auto *list = window.findChild<QListWidget *>("annotations");
    QCOMPARE(list->count(), 0);
    server.reply(2, {box("car", 600)});
    QTRY_COMPARE(list->count(), 1);
    approve->click();
    save->click();
    QVERIFY(records(QDir(dir.path()), "YOLO", "2").startsWith("0 0.67000000"));
    QCOMPARE(readImage(dir.filePath("images/2.png")).pixelColor(0, 0), MockVision::color(10));
}

void FolderCheck::unreadableImage()
{
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    QVERIFY(dir.isValid() && fixture(photos, {1, 2}));
    QFile corrupt(QDir(photos).filePath("1.png"));
    QVERIFY(corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(corrupt.write("broken"), 6);
    corrupt.close();
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, photos, dir.path(), "YOLO", "car"));
    auto *status = window.findChild<QLabel *>("visionStatus");
    QCOMPARE(status->text(), QStringLiteral("无法读取图片。"));
    QVERIFY(!window.findChild<QPushButton *>("saveImage")->isEnabled());
    auto *next = window.findChild<QPushButton *>("nextImage");
    QVERIFY(next->isEnabled());
    next->click();
    QCOMPARE(window.findChild<QLabel *>("filename")->text(), QStringLiteral("2.png"));
    QVERIFY(!QFile::exists(dir.filePath("labels/1.txt")));
    window.findChild<QPushButton *>("previousImage")->click();
    QVERIFY(fixture(photos, {1}));
    window.findChild<QPushButton *>("primary")->click();
    QTRY_VERIFY(!server.images().isEmpty() && server.images().last() == 1);
    QCOMPARE(status->text(), QStringLiteral("识别中"));
}

void FolderCheck::singleRetryAndEdit()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid() && fixture(dir.path(), {1}));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, false, dir.filePath("1.png"), dir.path(), "YOLO"));
    QTRY_COMPARE(server.images(), (QList<int>{1}));
    server.fail(0);
    auto *status = window.findChild<QLabel *>("visionStatus");
    QTRY_COMPARE(status->text(), QStringLiteral("识别失败"));
    auto *instruction = window.findChild<QLineEdit *>("instruction");
    instruction->setText(QStringLiteral("框出所有人"));
    auto *generate = window.findChild<QPushButton *>("primary");
    generate->click();
    QTRY_COMPARE(server.images().size(), 2);
    QVERIFY(server.requests().at(1).prompt.contains(instruction->text()));
    server.reply(1, {box("person", 100)});
    auto *list = window.findChild<QListWidget *>("annotations");
    QTRY_COMPARE(list->count(), 1);

    QTest::keyClick(instruction, Qt::Key_Return);
    QTRY_COMPARE(server.images().size(), 3);
    QCOMPARE(server.requests().at(2).prompt, server.requests().at(1).prompt);
    auto *canvas = window.findChild<Canvas *>();
    auto *menu = boxMenu(window, *canvas, screenPoint(*canvas, {40, 24}));
    QVERIFY(menu);
    auto *remove = action(menu, QStringLiteral("删除框"));
    QVERIFY(remove && remove->isEnabled());
    menu->hide();
    remove->trigger();
    QCOMPARE(list->count(), 0);
    server.reply(2, {box("person", 100)});
    QTRY_COMPARE(status->text(), QStringLiteral("识别完成"));
    QCOMPARE(list->count(), 0);
}

void FolderCheck::canvasGestures()
{
    Canvas canvas;
    canvas.resize(600, 360);
    QImage image(imageSize, QImage::Format_RGB32);
    image.fill(Qt::white);
    canvas.setImage(image);
    const QRectF existing(40, 25, 96, 53);
    canvas.setBoxes({{existing, QStringLiteral("car"), true}}, {Qt::blue}, {}, 0, Qt::green);
    canvas.show();

    const auto body = screenPoint(canvas, {68, 44});
    const auto inside = screenPoint(canvas, {109, 64});
    QSignalSpy drawn(&canvas, &Canvas::boxDrawn);
    QSignalSpy moved(&canvas, &Canvas::boxMoved);
    QSignalSpy selected(&canvas, &Canvas::selected);
    movePointer(canvas, QPoint(9, 10));
    QCOMPARE(canvas.cursor().shape(), Qt::ArrowCursor);
    movePointer(canvas, body);
    QCOMPARE(canvas.cursor().shape(), Qt::CrossCursor);
    const bool underMouse = canvas.underMouse();
    canvas.setAttribute(Qt::WA_UnderMouse);
    canvas.windowHandle()->setCursor(Qt::ArrowCursor);
    movePointer(canvas, body + QPoint(1, 0));
    QCOMPARE(canvas.windowHandle()->cursor().shape(), Qt::CrossCursor);
    canvas.setAttribute(Qt::WA_UnderMouse, underMouse);
    QTest::mouseClick(&canvas, Qt::LeftButton, {}, body);
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.front().front().toInt(), 0);

    const auto drag = [&canvas](QPoint start, QPoint end) {
        QTest::mousePress(&canvas, Qt::LeftButton, {}, start);
        movePointer(canvas, end, Qt::LeftButton);
        QTest::mouseRelease(&canvas, Qt::LeftButton, {}, end);
    };
    drag(QPoint(9, 10), body);
    QVERIFY(drawn.isEmpty() && moved.isEmpty());
    QVERIFY(canvas.armDrawing());
    drag(body, inside);
    QCOMPARE(drawn.size(), 1);
    QVERIFY(moved.isEmpty());
    QVERIFY(existing.contains(drawn.front().front().toRectF()));

    canvas.moveSelected();
    movePointer(canvas, body);
    QCOMPARE(canvas.cursor().shape(), Qt::SizeAllCursor);
    drag(body, screenPoint(canvas, {78, 52}));
    QCOMPARE(drawn.size(), 1);
    QCOMPARE(moved.size(), 1);
    QCOMPARE(moved.front().at(0).toInt(), 0);
    const auto translated = moved.front().at(1).toRectF();
    QCOMPARE(translated.size(), existing.size());
    QVERIFY(QLineF(translated.topLeft(), QPointF(50, 33)).length() < 1);

    drag(screenPoint(canvas, existing.bottomRight()), screenPoint(canvas, {155, 94}));
    QCOMPARE(drawn.size(), 1);
    QCOMPARE(moved.size(), 2);
    const auto resized = moved.last().at(1).toRectF();
    QCOMPARE(resized.topLeft(), existing.topLeft());
    QVERIFY(QLineF(resized.bottomRight(), QPointF(155, 94)).length() < 1);

    drag(screenPoint(canvas, {160, 35}), screenPoint(canvas, {190, 62}));
    QCOMPARE(drawn.size(), 2);
    QTest::mousePress(&canvas, Qt::LeftButton, {}, body);
    movePointer(canvas, inside, Qt::LeftButton);
    canvas.setImage(image);
    QTest::mouseRelease(&canvas, Qt::LeftButton, {}, inside);
    QCOMPARE(drawn.size(), 2);
    QCOMPARE(moved.size(), 2);
}

void FolderCheck::canvasOverlap()
{
    Canvas canvas;
    canvas.resize(600, 360);
    canvas.setImage(QImage(imageSize, QImage::Format_RGB32));
    canvas.show();
    const Annotation large{QRectF(25, 20, 150, 75), "car", true};
    const Annotation small{QRectF(27, 22, 25, 15), "person", true};
    const QVector<QColor> colors{Qt::blue, Qt::green};
    QSignalSpy selected(&canvas, &Canvas::selected);
    QSignalSpy context(&canvas, &Canvas::editRequested);
    const auto point = screenPoint(canvas, {27.5, 22.5});

    canvas.setBoxes({large, small}, colors, {}, 0, Qt::green);
    QTest::mouseClick(&canvas, Qt::LeftButton, {}, point);
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.takeFirst().front().toInt(), 1);

    canvas.setBoxes({small, large}, colors, {}, -1, Qt::green);
    QTest::mouseClick(&canvas, Qt::LeftButton, {}, point);
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.takeFirst().front().toInt(), 0);
    canvas.setBoxes({small, large}, colors, {}, 1, Qt::green);
    QContextMenuEvent rightClick(QContextMenuEvent::Mouse, point, canvas.mapToGlobal(point));
    QApplication::sendEvent(&canvas, &rightClick);
    QCOMPARE(context.size(), 1);
    QCOMPARE(context.front().front().toInt(), 0);
}

void FolderCheck::canvasDragBox()
{
    Canvas canvas;
    canvas.resize(600, 360);
    canvas.setImage(QImage(imageSize, QImage::Format_RGB32));
    const QRectF box(40, 25, 30, 20);
    const QVector<Annotation> boxes{{box, "car", true}};
    canvas.setBoxes(boxes, {Qt::blue}, {}, -1, Qt::green);
    connect(&canvas, &Canvas::selected, &canvas, [&](int index) {
        canvas.setBoxes(boxes, {Qt::blue}, {}, index, Qt::green);
    });
    canvas.show();
    QSignalSpy drawn(&canvas, &Canvas::boxDrawn);
    QSignalSpy moved(&canvas, &Canvas::boxMoved);
    const auto start = screenPoint(canvas, box.center());
    const auto end = screenPoint(canvas, {120, 75});
    QTest::mousePress(&canvas, Qt::LeftButton, {}, start);
    movePointer(canvas, end, Qt::LeftButton);
    QTest::mouseRelease(&canvas, Qt::LeftButton, {}, end);
    QCOMPARE(drawn.size(), 0);
    QCOMPARE(moved.size(), 1);
    QCOMPARE(moved.front().front().toInt(), 0);
    const auto translated = moved.front().at(1).toRectF();
    QCOMPARE(translated.size(), box.size());
    QVERIFY(QLineF(translated.center(), QPointF(120, 75)).length() < 1);

    const auto outsideImage = QPoint(590, 350);
    QTest::mousePress(&canvas, Qt::LeftButton, {}, start);
    movePointer(canvas, outsideImage, Qt::LeftButton);
    QTest::mouseRelease(&canvas, Qt::LeftButton, {}, outsideImage);
    QCOMPARE(drawn.size(), 0);
    QCOMPARE(moved.size(), 2);
    QCOMPARE(moved.last().at(1).toRectF().bottomRight(), QPointF(240, 120));
}

void FolderCheck::drawBoxShortcut()
{
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    QVERIFY(dir.isValid() && fixture(photos, {1}));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, photos, dir.path(), "YOLO", "car"));
    QTRY_COMPARE(server.images(), (QList<int>{1}));
    server.reply(0, {QJsonObject{{"label", "car"}, {"bbox_2d", QJsonArray{100, 100, 800, 800}}}});
    auto *list = window.findChild<QListWidget *>("annotations");
    QTRY_COMPARE(list->count(), 1);
    auto *canvas = window.findChild<Canvas *>();
    const auto drag = [&](QPointF from, QPointF to) {
        const auto start = screenPoint(*canvas, from);
        const auto end = screenPoint(*canvas, to);
        QTest::mousePress(canvas, Qt::LeftButton, {}, start);
        movePointer(*canvas, end, Qt::LeftButton);
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, end);
    };
    QSignalSpy drawn(canvas, &Canvas::boxDrawn);
    QSignalSpy moved(canvas, &Canvas::boxMoved);

    QTest::keyClick(list, Qt::Key_W);
    QVERIFY(pickClass(window, {"car"}, "car", [&] { drag({70, 40}, {110, 65}); }));
    QCOMPARE(drawn.size(), 1);
    QCOMPARE(moved.size(), 0);
    QCOMPARE(list->count(), 2);

    drag({89, 52}, {135, 80});
    QCOMPARE(drawn.size(), 1);
    QCOMPARE(moved.size(), 1);

    QTest::keyClick(canvas, Qt::Key_W);
    QTest::keyClick(canvas, Qt::Key_Escape);
    drag({89, 52}, {135, 80});
    QCOMPARE(drawn.size(), 1);
    QCOMPARE(moved.size(), 2);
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
