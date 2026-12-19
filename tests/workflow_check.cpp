#include "folder_check.h"
#include "window_driver.h"
#include "mock_vision.h"
#include "../src/protocol.h"

#include "../src/canvas.h"
#include "../src/window.h"

#include <QElapsedTimer>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QTimer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

void FolderCheck::whiteWorkspace()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid() && Driver::fixture(dir.path(), {1}));
    Window window(dir.filePath("config.json"));
    window.show();
    auto *welcome = window.findChild<QWidget *>("welcome");
    auto *canvas = window.findChild<Canvas *>();
    QVERIFY(welcome && welcome->isVisible() && canvas);

    auto frame = window.grab().toImage();
    const auto sample = [&](QWidget *widget, QPoint point = {6, 6}) {
        return frame.pixelColor(widget->mapTo(&window, point) * frame.devicePixelRatio());
    };
    const QColor white(Qt::white);
    QCOMPARE(sample(welcome), white);
    QCOMPARE(canvas->grab().toImage().pixelColor(6, 6), white);

    QVERIFY(Driver::openTask(window, false, dir.filePath("1.png"), dir.path(), "YOLO"));
    frame = window.grab().toImage();
    for (const auto *name : {"header", "inspector", "visionPanel"}) {
        auto *panel = window.findChild<QWidget *>(name);
        QVERIFY2(panel && panel->isVisible(), name);
        QCOMPARE(sample(panel, {6, 16}), white);
    }
    QCOMPARE(sample(canvas), white);
    QCOMPARE(sample(canvas, canvas->rect().center()), MockVision::color(1));
}

void FolderCheck::selectionUpdates()
{
    QTemporaryDir dir;
    const auto input = dir.filePath("photos");
    const auto output = dir.filePath("labels");
    QVERIFY(Driver::fixture(input, {1}) && QDir().mkpath(output));
    const auto source = QDir(input).filePath("1.png");
    QVector<Annotation> boxes;
    for (int i = 0; i < 200; ++i)
        boxes.append({QRectF((i % 20) * 12, (i / 20) * 12, 9, 9), "person", true});
    QString error;
    QVERIFY(Output(output, DatasetFormat::Yolo, {"person"}).save(source, readImage(source), boxes, &error));
    Window window(dir.filePath("config.json"));
    window.show();
    QVERIFY(Driver::openTask(window, true, input, output, "YOLO"));
    auto *list = window.findChild<QListWidget *>("annotations");
    QCOMPARE(list->count(), boxes.size());
    list->setCurrentRow(0);
    QSignalSpy resets(list->model(), &QAbstractItemModel::modelReset);
    QSignalSpy inserts(list->model(), &QAbstractItemModel::rowsInserted);
    QElapsedTimer timer;
    timer.start();
    for (int i = 1; i <= 100; ++i)
        list->setCurrentRow(i);
    const auto elapsed = timer.nsecsElapsed() / 1000;
    qInfo() << "200 annotations, 100 selections (us)" << elapsed << "resets" << resets.size()
            << "inserts" << inserts.size();
    QCOMPARE(list->currentRow(), 100);
    QCOMPARE(resets.size(), 0);
    QCOMPARE(inserts.size(), 0);
}

void FolderCheck::contourNavigation()
{
    QTemporaryDir dir;
    const auto input = dir.filePath("photos");
    const auto output = dir.filePath("labels");
    QVERIFY(Driver::fixture(input, {1, 2}) && QDir().mkpath(output));
    const auto source = QDir(input).filePath("1.png");
    QString error;
    QVERIFY(Output(output, DatasetFormat::Yolo, {"person"}).save(source, readImage(source), {}, &error));
    Window window(dir.filePath("config.json"));
    window.show();
    QVERIFY(Driver::openTask(window, true, input, output, "YOLO", {}, Driver::CancelAt::None,
                             false, Driver::LegacySource::Unspecified, true));
    auto *canvas = window.findChild<Canvas *>();
    auto *filename = window.findChild<QLabel *>("filename");
    auto *previous = window.findChild<QPushButton *>("previousImage");
    QVERIFY(previous);
    QCOMPARE(filename->text(), QStringLiteral("2.png"));
    QVERIFY(canvas->armContour());
    QTest::mouseClick(canvas, Qt::LeftButton, {}, Driver::screenPoint(*canvas, {25, 20}));
    QVERIFY(canvas->contourHasPoints());
    QTest::keyClick(canvas, Qt::Key_Left);
    QCOMPARE(filename->text(), QStringLiteral("2.png"));
    QVERIFY(canvas->contourHasPoints());
    QVERIFY(!previous->isEnabled());
    QTimer::singleShot(0, &window, [] {
        if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            dialog->button(QMessageBox::Cancel)->click();
    });
    QVERIFY(!window.close());
    QVERIFY(canvas->contourHasPoints());
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(previous->isEnabled());
    previous->click();
    QCOMPARE(filename->text(), QStringLiteral("1.png"));
}

void FolderCheck::protocolCoordinates()
{
    const QJsonObject box{{"label", "Person"}, {"box_2d", QJsonArray{100, 250, 300, 750}},
                          {"bbox_2d", QJsonArray{0, 100, 500, 600}}};
    const auto parse = [&](VisionProvider provider) {
        return Protocol::detections({box}, QSize(240, 120), provider, {"PERSON"});
    };
    const auto gemini = parse(VisionProvider::Gemini);
    const auto standard = parse(VisionProvider::Compatible);
    QVERIFY(gemini && standard);
    QCOMPARE(gemini->size(), 1);
    QCOMPARE(standard->size(), 1);
    QCOMPARE(gemini->first().bounds, QRectF(60, 12, 120, 24));
    QCOMPARE(standard->first().bounds, QRectF(0, 12, 120, 60));
    QCOMPARE(standard->first().label, QStringLiteral("PERSON"));
    const QJsonObject invalid{{"label", "person"}, {"bbox_2d", QJsonArray{0, -1, 3, 4}}};
    QVERIFY(!Protocol::detections({invalid}, QSize(240, 120), VisionProvider::Compatible, {"person"}));
    const auto reply = [](const QJsonArray &parts) {
        const QJsonObject candidate{{"content", QJsonObject{{"parts", parts}}}};
        return Protocol::reply({{"candidates", QJsonArray{candidate}}}, VisionApi::Gemini).text;
    };
    const QJsonObject thought{{"thought", true}, {"text", "internal"}};
    QVERIFY(reply({thought}).isEmpty());
    const auto empty = reply({thought, QJsonObject{{"text", R"({"objects":[]})"}}});
    QVERIFY(Protocol::items(empty, false).isArray());
    QVERIFY(Protocol::items(empty, false).toArray().isEmpty());
}

void FolderCheck::cancelEncoding()
{
    MockVision server;
    QVERIFY(setup(server));
    VisionClient client(nullptr, configPath_);
    QSignalSpy ready(&client, &VisionClient::boxesReady);
    QSignalSpy failed(&client, &VisionClient::failed);
    QImage image(3072, 2048, QImage::Format_RGB32);
    image.fill(MockVision::color(1));
    client.detect(image, "stale");
    client.cancel();
    image.fill(MockVision::color(2));
    client.detect(image, QStringLiteral("标注出图片中的人"));
    QTRY_COMPARE(server.images(), QList<int>{2});
    QVERIFY(server.requests().first().prompt.contains(QStringLiteral("标注出图片中的人")));
    server.reply(0, {});
    QTRY_COMPARE(ready.size(), 1);
    QCOMPARE(server.images(), QList<int>{2});
    QCOMPARE(failed.size(), 0);
}

void FolderCheck::reentrantInsertion()
{
    Canvas canvas;
    canvas.resize(640, 400);
    QImage image(Driver::imageSize, QImage::Format_RGB32);
    image.fill(Qt::black);
    canvas.setImage(image);
    const QPolygonF outline{{10, 10}, {60, 10}, {60, 40}, {10, 40}};
    canvas.setBoxes({{{10, 10, 50, 30}, "car", true, {outline}, true}}, {Qt::red}, {}, 0, Qt::red);
    connect(&canvas, &Canvas::contourEditStarted, &canvas, [&canvas] {
        canvas.setBoxes({}, {}, {}, -1, Qt::blue);
    });
    QSignalSpy started(&canvas, &Canvas::contourEditStarted);
    QSignalSpy changed(&canvas, &Canvas::contourChanged);
    QTest::mouseClick(&canvas, Qt::LeftButton, Qt::ControlModifier, Driver::screenPoint(canvas, {35, 10}));
    QCOMPARE(started.size(), 1);
    QCOMPARE(changed.size(), 0);
}
