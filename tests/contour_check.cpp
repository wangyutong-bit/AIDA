#include "folder_check.h"
#include "mock_vision.h"
#include "window_driver.h"

#include "../src/canvas.h"
#include "../src/contour.h"
#include "../src/dataset_rows.h"
#include "../src/window.h"

#include <QApplication>
#include <QAction>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>

namespace {
QPolygonF polygon(std::initializer_list<QPointF> points) { return QPolygonF(points); }

QPushButton *button(Window &window, const char *name) { return window.findChild<QPushButton *>(name); }

bool openWithContours(Window &window, bool batch, const QString &source, const QString &output)
{
    return Driver::openTask(window, batch, source, output, {}, {}, Driver::CancelAt::None, false,
                            Driver::LegacySource::Unspecified, true);
}

void mouse(Canvas &canvas, QEvent::Type type, const QPoint &position, Qt::MouseButton button,
           Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QMouseEvent event(type, position, canvas.mapToGlobal(position), button, buttons, modifiers);
    QApplication::sendEvent(&canvas, &event);
}

void click(Canvas &canvas, const QPoint &position, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    mouse(canvas, QEvent::MouseButtonPress, position, Qt::LeftButton, Qt::LeftButton, modifiers);
    mouse(canvas, QEvent::MouseButtonRelease, position, Qt::LeftButton, Qt::NoButton, modifiers);
}

QPoint screen(const Canvas &canvas, const QSize &size, const QPointF &pixel)
{
    const double scale = qMin(double(canvas.width() - 40) / size.width(), double(canvas.height() - 40) / size.height());
    return (QPointF(canvas.width() - size.width() * scale, canvas.height() - size.height() * scale) / 2 + pixel * scale).toPoint();
}

QVector<Annotation> restore(const QString &output, const QString &source)
{
    Output reader(output, DatasetFormat::Yolo, {});
    SavedBoxes saved;
    const std::atomic_bool stop{false};
    QString error;
    if (!reader.restore({source}, saved, stop, &error))
        qWarning().noquote() << error;
    return saved.value(source).boxes;
}

bool exportFrom(Window &window, const QString &output, const char *action, const QString &folder)
{
    QTimer closeMessage;
    QObject::connect(&closeMessage, &QTimer::timeout, &window, [] {
        if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            message->accept();
    });
    closeMessage.start(10);
    window.findChild<QAction *>(action)->trigger();
    const auto path = QDir(output).filePath(folder);
    for (int attempt = 0; attempt < 100; ++attempt) {
        QTest::qWait(15);
        if (QFileInfo::exists(path) && button(window, "exportContours")->isEnabled())
            return true;
    }
    return false;
}

void zoomAt(Canvas &canvas, const QPoint &point)
{
    QWheelEvent zoom(point, canvas.mapToGlobal(point), {}, {0, 720}, Qt::NoButton,
                     Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&canvas, &zoom);
}

void removeRing(Canvas &canvas, const QPoint &point)
{
    QTimer::singleShot(25, &canvas, [] {
        if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
            if (auto *action = Driver::action(menu, "Delete This Ring")) {
                menu->setActiveAction(action);
                QTest::keyClick(menu, Qt::Key_Return);
            } else {
                menu->close();
            }
        }
    });
    QContextMenuEvent context(QContextMenuEvent::Mouse, point, canvas.mapToGlobal(point));
    QApplication::sendEvent(&canvas, &context);
}
}

void FolderCheck::contourGeometry()
{
    const QSize size(40, 30);
    const auto outer = polygon({{2, 2}, {30, 2}, {30, 26}, {2, 26}});
    const auto hole = polygon({{8, 8}, {18, 8}, {18, 18}, {8, 18}});
    const auto island = polygon({{34, 3}, {38, 3}, {38, 8}, {34, 8}});
    QVERIFY(validContour({outer, hole, island}, size));
    QVERIFY(!validContour({polygon({{2, 2}, {5, 5}, {8, 8}})}, size));
    QList<QLineF> conflicts;
    QVERIFY(!validContour({polygon({{2, 2}, {10, 10}, {2, 10}, {10, 2}})}, size, &conflicts));
    QCOMPARE(conflicts.size(), 2);
    QVERIFY(!validContour({outer, polygon({{25, 3}, {34, 3}, {34, 8}, {25, 8}})}, size));
    QImage mask(size, QImage::Format_Grayscale8);
    mask.fill(0);
    for (int y = 2; y < 20; ++y) {
        for (int x = 0; x < 20; ++x)
            mask.scanLine(y)[x] = x >= 5 && x < 15 && y >= 5 && y < 15 ? 0 : 255;
    }
    mask.scanLine(20)[20] = 255;
    const auto rings = traceMask(mask, size);
    QCOMPARE(rings.size(), 3);
    QVERIFY(validContour(rings, size));
    const auto path = contourPath(rings);
    QVERIFY(path.contains({1.5, 2.5}));
    QVERIFY(!path.contains({10.5, 10.5}));
    QVERIFY(path.contains({20.5, 20.5}));

    const QVector<Annotation> boxes{{{0, 0, 40, 30}, "person", false, {outer, hole, island}, true}};
    QJsonArray annotations;
    QByteArray labels;
    QString error;
    QVERIFY(makeSegmentationRows(size, boxes, {"person"}, labels, &annotations, {}, 1, 1, &error));
    const auto object = annotations[0].toObject();
    QCOMPARE(object.value("area").toInt(), 592);
    QCOMPARE(object.value("bbox").toArray(), (QJsonArray{2, 2, 36, 24}));
    QVERIFY(object.value("segmentation").toObject().value("counts").isString());
    QVERIFY(!makeSegmentationRows(size, boxes, {"person"}, labels, nullptr, {}, 1, 1, &error));
    QVERIFY(error.contains("instance 1"));
    const QVector<Annotation> single{{{0, 0, 40, 30}, "person", true, {outer}, true}};
    QVERIFY(makeSegmentationRows(size, single, {"person"}, labels, &annotations, {}, 1, 2, &error));
    const auto polygons = annotations[1].toObject().value("segmentation").toArray();
    QCOMPARE(polygons.size(), 1);
    QCOMPARE(polygons[0].toArray().size(), 8);

    QTemporaryDir dir;
    const auto source = dir.filePath("source.png");
    QVERIFY(mask.save(source));
    for (const auto format : {DatasetFormat::Yolo, DatasetFormat::Coco}) {
        Output project(dir.path(), format, {"person"});
        QVERIFY(project.save(source, mask, boxes, &error, true, false));
        QVERIFY(Output::existing(dir.path()).contains(format));
        SavedBoxes saved;
        const std::atomic_bool stop{false};
        QVERIFY(project.restore({source}, saved, stop, &error));
        QVERIFY(saved.contains(source));
        const auto &instance = saved.constFind(source)->boxes.front();
        QVERIFY(!instance.approved && instance.contourApproved);
        QCOMPARE(instance.contour, boxes.front().contour);
    }
}

void FolderCheck::annotationModes_data()
{
    QTest::addColumn<QString>("format");
    QTest::newRow("YOLO") << QStringLiteral("YOLO");
    QTest::newRow("COCO") << QStringLiteral("COCO");
}

void FolderCheck::annotationModes()
{
    QFETCH(QString, format);
    QTemporaryDir dir;
    const auto input = dir.filePath("input");
    const auto output = dir.filePath("output");
    QVERIFY(Driver::fixture(input, {1}) && QDir().mkpath(output));
    Window window(dir.filePath("settings.json"));
    window.show();
    auto *canvas = window.findChild<Canvas *>();
    auto *list = window.findChild<QListWidget *>("annotations");
    const bool yolo = format == QStringLiteral("YOLO");
    const char *action = yolo ? "exportYoloSegmentation" : "exportCocoSegmentation";
    const QDir dataset(QDir(output).filePath(yolo ? QStringLiteral("segmentation/yolo") : QStringLiteral("segmentation/coco")));

    QVERIFY(Driver::openTask(window, true, input, output, format, "person"));
    QVERIFY(!button(window, "drawContour")->isVisible());
    QVERIFY(!canvas->armContour());
    QVERIFY(Driver::openTask(window, true, input, output, format, "person\ncar", Driver::CancelAt::None, false,
                             Driver::LegacySource::Unspecified, true));
    QVERIFY(button(window, "drawContour")->isVisible());
    QCOMPARE(button(window, "exportContours")->menu()->actions().front()->objectName(), QString::fromLatin1(action));
    button(window, "drawContour")->click();
    const auto at = [canvas](double x, double y) { return Driver::screenPoint(*canvas, {x, y}); };
    click(*canvas, at(35, 20));
    click(*canvas, at(105, 25));
    click(*canvas, at(75, 84));
    QTimer::singleShot(40, &window, [] {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
            dialog->reject();
    });
    QTest::keyClick(canvas, Qt::Key_Return);
    QVERIFY(canvas->drawingContour());
    QCOMPARE(list->count(), 0);
    QVERIFY(Driver::pickClass(window, {"person", "car"}, "person", [&] { QTest::keyClick(canvas, Qt::Key_Return); }));
    QCOMPARE(list->count(), 1);
    QVERIFY(list->item(0)->text().contains("Contour Pending Review"));
    button(window, "approveContour")->click();
    Driver::saveKey(canvas);
    const auto rows = Driver::records(dataset, format, "1");
    QVERIFY(!rows.isEmpty());
    if (yolo)
        QCOMPARE(rows.trimmed().split(' ').size(), 7);
    else
        QCOMPARE(QJsonDocument::fromJson(rows).array().first().toObject().value("segmentation").toArray().size(), 1);

    QVERIFY(Driver::openTask(window, true, input, output, {}, {}, Driver::CancelAt::None, false,
                             Driver::LegacySource::Unspecified, false));
    QVERIFY(!button(window, "drawContour")->isVisible());
    QCOMPARE(list->count(), 1);
    QVERIFY(!list->item(0)->text().contains("Contour"));
    QVERIFY(Driver::openTask(window, true, input, output, {}));
    QVERIFY(button(window, "drawContour")->isVisible());
    QCOMPARE(list->count(), 1);
    QVERIFY(list->item(0)->text().contains("Contour Confirmed"));
    list->setCurrentRow(0);
    const auto from = at(35, 20);
    mouse(*canvas, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    mouse(*canvas, QEvent::MouseMove, from + QPoint(8, 5), Qt::NoButton, Qt::LeftButton);
    mouse(*canvas, QEvent::MouseButtonRelease, from + QPoint(8, 5), Qt::LeftButton, Qt::NoButton);
    QVERIFY(list->item(0)->text().contains("Contour Pending Review"));
    Driver::saveKey(canvas);
    QVERIFY(Driver::records(dataset, format, "1").isEmpty());
    if (yolo)
        QVERIFY(!dataset.exists("images/1.png"));
    button(window, "approveContour")->click();
    Driver::saveKey(canvas);
    const auto revised = Driver::records(dataset, format, "1");
    QVERIFY(!revised.isEmpty() && revised != rows);
    Driver::saveKey(canvas);
    if (yolo)
        QCOMPARE(Driver::records(dataset, format, "1"), revised);
    else
        QCOMPARE(QJsonDocument::fromJson(Driver::records(dataset, format, "1")).array().size(), 1);
    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QCOMPARE(list->count(), 0);
    QVERIFY(!button(window, "saveImage")->isEnabled());
    button(window, "approveAll")->click();
    Driver::saveKey(canvas);
    QVERIFY(dataset.exists("images/1.png"));
    if (yolo) {
        QVERIFY(dataset.exists("labels/1.txt"));
        QVERIFY(Driver::records(dataset, format, "1").isEmpty());
    } else {
        QCOMPARE(Driver::records(dataset, format, "1"), QByteArray("[]"));
    }
}

void FolderCheck::singleClassOrder()
{
    QTemporaryDir dir;
    const auto source = dir.filePath("1.png");
    const auto output = dir.filePath("labels");
    QVERIFY(Driver::fixture(dir.path(), {1}) && QDir().mkpath(output));
    const auto image = readImage(source);
    const auto ring = polygon({{10, 10}, {50, 10}, {30, 45}});
    const QVector<Annotation> boxes{{{10, 10, 40, 35}, "person", true, {ring}, true}};
    QString error;
    Output project(output, DatasetFormat::Yolo, {"car", "person"});
    QVERIFY(project.save(source, image, boxes, &error));
    QVERIFY(project.saveContours(source, image, boxes, {}, false, &error));
    Window window(dir.filePath("config.json"));
    window.show();
    QVERIFY(openWithContours(window, false, source, output));
    QVERIFY(exportFrom(window, output, "exportYoloSegmentation", "yolo-segmentation"));
    const QDir copy(QDir(output).filePath("yolo-segmentation"));
    QCOMPARE(Driver::read(copy.filePath("classes.txt")), QByteArray("car\nperson\n"));
    QVERIFY(Driver::read(copy.filePath("labels/1.txt")).startsWith("1 "));
}

void FolderCheck::manualContours()
{
    QTemporaryDir dir;
    const auto input = dir.filePath("input");
    const auto output = dir.filePath("output");
    QVERIFY(Driver::fixture(input, {1}) && QDir().mkpath(output));
    const auto source = QDir(input).filePath("1.png");
    const QVector<Annotation> old{{{25, 25, 45, 60}, "person", true}};
    QString error;
    QVERIFY(Output(output, DatasetFormat::Yolo, {"person"}).save(source, readImage(source), old, &error));
    const auto config = dir.filePath("settings.json");
    const auto previousModel = qgetenv("AIDA_SEGMENTATION_MODEL_DIR");
    qputenv("AIDA_SEGMENTATION_MODEL_DIR", dir.filePath("missing").toUtf8());
    Window window(config);
    window.show();
    QVERIFY(openWithContours(window, true, input, output));
    auto *canvas = window.findChild<Canvas *>();
    auto *list = window.findChild<QListWidget *>("annotations");
    list->setCurrentRow(0);
    button(window, "generateContour")->click();
    auto *notice = window.findChild<QLabel *>("contourStatus");
    QTRY_VERIFY(notice->text().contains("Use Draw Contour"));
    if (previousModel.isNull())
        qunsetenv("AIDA_SEGMENTATION_MODEL_DIR");
    else
        qputenv("AIDA_SEGMENTATION_MODEL_DIR", previousModel);

    QSignalSpy change(canvas, &Canvas::contourChanged);
    const auto at = [&](double x, double y) { return Driver::screenPoint(*canvas, {x, y}); };
    button(window, "drawContour")->click();
    click(*canvas, at(30, 30));
    click(*canvas, at(57, 73));
    click(*canvas, at(30, 73));
    click(*canvas, at(54, 30));
    QTest::keyClick(canvas, Qt::Key_Return);
    QVERIFY(notice->text().contains("crossings"));
    QCOMPARE(change.size(), 0);
    QTest::keyClick(canvas, Qt::Key_Escape);
    button(window, "drawContour")->click();
    QCOMPARE(button(window, "drawContour")->text(), QString("Finish Contour"));
    click(*canvas, at(110, 25));
    QTest::keyClick(canvas, Qt::Key_Backspace);
    QVERIFY(notice->text().contains("Vertices 0"));
    click(*canvas, at(30, 30));
    click(*canvas, at(56, 31));
    const auto twoPoints = canvas->grab().toImage();
    click(*canvas, at(65, 40));
    mouse(*canvas, QEvent::MouseMove, at(66, 42), Qt::NoButton, Qt::NoButton);
    QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(canvas->grab().toImage(), twoPoints);
    QVERIFY(notice->text().contains("Vertices 2"));
    click(*canvas, at(64, 41));
    QTest::keyClick(canvas, Qt::Key_Backspace);
    QCOMPARE(canvas->grab().toImage(), twoPoints);
    click(*canvas, at(56, 74));
    click(*canvas, at(30, 74));
    const auto beforePreview = canvas->grab().toImage();
    mouse(*canvas, QEvent::MouseMove, at(111, 98), Qt::NoButton, Qt::NoButton);
    QVERIFY(canvas->grab().toImage() != beforePreview);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(canvas, &leave);
    QCOMPARE(canvas->grab().toImage(), beforePreview);
    QTest::keyClick(canvas, Qt::Key_Enter, Qt::KeypadModifier);
    QCOMPARE(change.size(), 1);
    QVERIFY(list->item(0)->text().contains("Contour Pending Review"));
    button(window, "approveContour")->click();
    click(*canvas, at(56, 55), Qt::ControlModifier);
    QCOMPARE(change.size(), 2);
    QVERIFY(list->item(0)->text().contains("Contour Pending Review"));

    const QPoint from = at(56, 74);
    const QPoint to = at(96, 84);
    mouse(*canvas, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    mouse(*canvas, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    mouse(*canvas, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(change.size(), 3);
    Driver::saveKey(canvas);
    auto boxes = restore(output, source);
    QCOMPARE(boxes.size(), 1);
    QVERIFY(boxes[0].approved && !boxes[0].contourApproved);
    QVERIFY(boxes[0].contour.front().boundingRect().right() > boxes[0].bounds.right());

    button(window, "drawContour")->click();
    click(*canvas, at(142, 32));
    click(*canvas, at(198, 36));
    click(*canvas, at(169, 84));
    button(window, "drawContour")->click();
    QCOMPARE(list->count(), 2);
    button(window, "approveContour")->click();
    Driver::saveKey(canvas);
    boxes = restore(output, source);
    QCOMPARE(boxes.size(), 2);
    QVERIFY(boxes[1].contourApproved);
    QVERIFY(window.close());
    Window reopened(config);
    reopened.show();
    QVERIFY(Driver::openTask(reopened, true, input, output, {}));
    list = reopened.findChild<QListWidget *>("annotations");
    QCOMPARE(list->count(), 2);
    QVERIFY(list->item(0)->text().contains("Contour Pending Review"));
    QVERIFY(list->item(1)->text().contains("Contour Confirmed"));
    QVERIFY(exportFrom(reopened, output, "exportYoloSegmentation", "yolo-segmentation"));
    QVERIFY(exportFrom(reopened, output, "exportCocoSegmentation", "coco-segmentation"));
    const auto coco = QJsonDocument::fromJson(Driver::read(QDir(output).filePath("coco-segmentation/annotations.json")));
    const auto exported = coco.object().value("annotations").toArray();
    QCOMPARE(exported.size(), 1);
    const auto contour = exported[0].toObject().value("segmentation").toArray();
    QCOMPARE(contour.size(), 1);
    QVERIFY(contour[0].isArray());
    QCOMPARE(Driver::read(QDir(output).filePath("yolo-segmentation/labels/1.txt")).trimmed().split(' ').size(), 7);
}

void FolderCheck::manualContourAfterDetectionFailure()
{
    QTemporaryDir dir;
    const auto input = dir.filePath("input");
    const auto output = dir.filePath("output");
    QVERIFY(Driver::fixture(input, {1}) && QDir().mkpath(output));
    MockVision server;
    QVERIFY(server.listen());
    const auto config = dir.filePath("settings.json");
    {
        VisionClient settings(nullptr, config);
        QCOMPARE(settings.saveProfile({{}, "Detection", {VisionProvider::Compatible, server.url(), "fixture-model"}}, "fixture-key"),
                 QString{});
        QCOMPARE(settings.activateProfile(settings.profiles().front().id), QString{});
    }
    Window window(config);
    window.show();
    QVERIFY(Driver::openTask(window, true, input, output, "YOLO", "person", Driver::CancelAt::None, false,
                             Driver::LegacySource::Unspecified, true));
    QTRY_COMPARE(server.requests().size(), 1);
    server.fail(0);
    auto *error = button(window, "visionError");
    QTRY_VERIFY(error->isVisible());

    auto *canvas = window.findChild<Canvas *>();
    auto *list = window.findChild<QListWidget *>("annotations");
    auto *cancel = button(window, "cancelContour");
    button(window, "drawContour")->click();
    QVERIFY(cancel->isVisible());
    cancel->click();
    QVERIFY(!canvas->drawingContour() && !cancel->isVisible());
    button(window, "drawContour")->click();
    click(*canvas, Driver::screenPoint(*canvas, {34, 28}));
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!canvas->drawingContour() && !cancel->isVisible());
    button(window, "drawContour")->click();
    click(*canvas, Driver::screenPoint(*canvas, {34, 28}));
    click(*canvas, Driver::screenPoint(*canvas, {102, 35}));
    click(*canvas, Driver::screenPoint(*canvas, {56, 88}));
    bool askedForClass = false;
    QTimer closeClass;
    closeClass.setSingleShot(true);
    connect(&closeClass, &QTimer::timeout, &window, [&askedForClass] {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            askedForClass = true;
            dialog->reject();
        }
    });
    closeClass.start(30);
    QTest::keyClick(canvas, Qt::Key_Return);
    closeClass.stop();
    QVERIFY(!askedForClass);
    QCOMPARE(list->count(), 1);
    QVERIFY(list->item(0)->text().contains("Contour Pending Review"));
    button(window, "approveContour")->click();
    Driver::saveKey(canvas);
    QVERIFY(QFileInfo::exists(QDir(output).filePath("segmentation/yolo/labels/1.txt")));
}

void FolderCheck::restoredFirstContour()
{
    if (qEnvironmentVariableIsEmpty("AIDA_CONTOUR_ACCEPTANCE_DIR"))
        QSKIP("Real-image acceptance fixture was not configured.");
    const QDir fixture(qEnvironmentVariable("AIDA_CONTOUR_ACCEPTANCE_DIR"));
    QTemporaryDir dir;
    const QDir input(dir.filePath("input"));
    const auto output = dir.filePath("output");
    QVERIFY(QDir().mkpath(input.path()) && QDir().mkpath(output));
    const auto first = input.filePath("1.jpg");
    const auto second = input.filePath("2.jpg");
    QVERIFY(QFile::copy(fixture.filePath("sample.jpg"), first) && QFile::copy(first, second));
    QString error;
    const QVector<Annotation> old{{{74.08, 59.87, 199.8, 266.4}, "person", true}};
    QVERIFY(Output(output, DatasetFormat::Coco, {"person"}).save(first, readImage(first), old, &error));
    Window window(dir.filePath("settings.json"));
    window.show();
    QVERIFY(openWithContours(window, true, input.path(), output));
    QCOMPARE(window.findChild<QLabel *>("filename")->text(), QStringLiteral("1.jpg"));
    auto *list = window.findChild<QListWidget *>("annotations");
    QCOMPARE(list->count(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(list->item(0)->text().contains("Contour Pending Review"), 12000);
    QVERIFY(!button(window, "nextImage")->isEnabled());
    QVERIFY(list->item(0)->text().contains("person  ·  Confirmed"));
    list->setCurrentRow(0);
    button(window, "approveContour")->click();
    Driver::saveKey(window.findChild<Canvas *>());
}

void FolderCheck::automaticContours()
{
    if (qEnvironmentVariableIsEmpty("AIDA_CONTOUR_ACCEPTANCE_DIR"))
        QSKIP("Real-image acceptance fixture was not configured.");
    const QDir fixture(qEnvironmentVariable("AIDA_CONTOUR_ACCEPTANCE_DIR"));
    QTemporaryDir dir;
    const QDir input(dir.filePath("input"));
    const auto output = dir.filePath("output");
    QVERIFY(QDir().mkpath(input.path()) && QDir().mkpath(output));
    const auto source = fixture.filePath("sample.jpg");
    QVERIFY(QFile::copy(source, input.filePath("1.jpg")) && QFile::copy(source, input.filePath("2.jpg")));
    const auto image = readImage(source);
    const auto old = QJsonDocument::fromJson(Driver::read(fixture.filePath("boxes.json"))).array();
    QCOMPARE(old.size(), 2);
    QJsonArray detections;
    for (const auto entry : old) {
        const auto rect = entry.toArray();
        const auto x = rect[0].toDouble();
        const auto y = rect[1].toDouble();
        const auto right = x + rect[2].toDouble();
        const auto bottom = y + rect[3].toDouble();
        const QJsonArray coordinates{qRound(1000 * x / image.width()), qRound(1000 * y / image.height()),
                                     qRound(1000 * right / image.width()), qRound(1000 * bottom / image.height())};
        detections.append(QJsonObject{{"label", "person"}, {"bbox_2d", coordinates}});
    }
    MockVision server;
    QVERIFY(server.listen());
    const auto settingsPath = dir.filePath("settings.json");
    {
        VisionClient settings(nullptr, settingsPath);
        QCOMPARE(settings.saveProfile({{}, "Detection mock", {VisionProvider::Compatible, server.url(), "detector"}}, "fixture-key"),
                 QString{});
        QCOMPARE(settings.activateProfile(settings.profiles().front().id), QString{});
    }
    Window window(settingsPath);
    window.show();
    QVERIFY(Driver::openTask(window, true, input.path(), output, "COCO", "person", Driver::CancelAt::None, false,
                             Driver::LegacySource::Unspecified, true));
    auto *list = window.findChild<QListWidget *>("annotations");
    auto *filename = window.findChild<QLabel *>("filename");
    QTRY_COMPARE(server.requests().size(), 1);
    server.reply(0, detections);
    QTRY_COMPARE_WITH_TIMEOUT(list->count(), 2, 20000);
    const auto notice = window.findChild<QLabel *>("contourStatus")->text();
    QVERIFY2(list->item(0)->text().contains("Contour Pending Review"), qPrintable(notice));
    QVERIFY2(list->item(1)->text().contains("Contour Pending Review"), qPrintable(notice));
    QTRY_COMPARE(server.requests().size(), 2);
    list->setCurrentRow(0);
    button(window, "approveContour")->click();
    Driver::saveKey(window.findChild<Canvas *>());
    QCOMPARE(filename->text(), QStringLiteral("1.jpg"));
    QVERIFY(!button(window, "nextImage")->isEnabled());
    const QDir dataset(QDir(output).filePath("segmentation/coco"));
    const auto rows = QJsonDocument::fromJson(Driver::records(dataset, "COCO", "1")).array();
    QCOMPARE(rows.size(), 1);
    QVERIFY(!rows.first().toObject().value("segmentation").isNull());
    server.reply(1, detections);
    QTRY_COMPARE_WITH_TIMEOUT(filename->text(), QStringLiteral("2.jpg"), 20000);
    QCOMPARE(list->count(), 2);
    QVERIFY(list->item(0)->text().contains("Contour Pending Review"));
    QVERIFY(list->item(1)->text().contains("Contour Pending Review"));
    QCOMPARE(server.requests().size(), 2);
    list->setCurrentRow(0);
    button(window, "approveContour")->click();
    Driver::saveKey(window.findChild<Canvas *>());
    const auto combined = QJsonDocument::fromJson(Driver::read(dataset.filePath("annotations.json"))).object();
    QCOMPARE(combined.value("images").toArray().size(), 2);
    const auto annotations = combined.value("annotations").toArray();
    QCOMPARE(annotations.size(), 2);
    QVERIFY(annotations[0].toObject().value("id") != annotations[1].toObject().value("id"));
    QCOMPARE(QJsonDocument::fromJson(Driver::records(dataset, "COCO", "1")).array(), rows);
}

void FolderCheck::realContours()
{
    const QDir fixture(qEnvironmentVariable("AIDA_CONTOUR_ACCEPTANCE_DIR"));
    if (qEnvironmentVariableIsEmpty("AIDA_CONTOUR_ACCEPTANCE_DIR"))
        QSKIP("Real-image acceptance fixture was not configured.");
    QTemporaryDir run(fixture.filePath("run-XXXXXX"));
    QVERIFY(run.isValid());
    const auto output = run.filePath("output");
    QVERIFY(QDir().mkpath(output));
    const auto source = fixture.filePath("sample.jpg");
    const auto image = readImage(source);
    QVERIFY(!image.isNull());
    const auto rawBoxes = QJsonDocument::fromJson(Driver::read(fixture.filePath("boxes.json"))).array();
    QCOMPARE(rawBoxes.size(), 2);
    QVector<Annotation> old;
    for (const auto value : rawBoxes) {
        const auto b = value.toArray();
        old.append({{b[0].toDouble(), b[1].toDouble(), b[2].toDouble(), b[3].toDouble()}, "person", true});
    }
    QString error;
    QVERIFY(Output(output, DatasetFormat::Yolo, {"person"}).save(source, image, old, &error, true));
    const auto config = run.filePath("settings.json");
    Window window(config);
    window.show();
    QVERIFY(openWithContours(window, false, source, output));
    auto *canvas = window.findChild<Canvas *>();
    auto *list = window.findChild<QListWidget *>("annotations");
    QCOMPARE(list->count(), 2);
    QVERIFY(list->item(0)->text().contains("Contour Needed"));
    list->setCurrentRow(0);
    button(window, "generateContour")->click();
    QTRY_VERIFY_WITH_TIMEOUT(button(window, "generateContour")->isEnabled(), 60000);
    const auto status = window.findChild<QLabel *>("contourStatus")->text();
    QVERIFY2(list->item(0)->text().contains("Contour Pending Review"), qPrintable(status));
    QVERIFY(list->item(1)->text().contains("Contour Needed"));
    Driver::saveKey(canvas);
    const auto inferred = restore(output, source);
    QCOMPARE(inferred.size(), 2);
    QVERIFY(canvas->grab().save(run.filePath("candidate.png")));
    auto rings = inferred[0].contour;
    QVERIFY(!rings.isEmpty());
    QSignalSpy change(canvas, &Canvas::contourChanged);
    while (rings.size() > 1) {
        const auto small = std::min_element(rings.cbegin(), rings.cend(), [](const auto &a, const auto &b) {
            return polygonArea(a) < polygonArea(b);
        });
        QVERIFY(polygonArea(*small) < 30);
        const auto at = screen(*canvas, image.size(), small->front());
        zoomAt(*canvas, at);
        const auto count = change.size();
        removeRing(*canvas, at);
        QCOMPARE(change.size(), count + 1);
        const auto reduced = qvariant_cast<QList<QPolygonF>>(change.last()[1]);
        QCOMPARE(reduced.size(), rings.size() - 1);
        rings = reduced;
        canvas->fit();
    }
    change.clear();
    const auto &ring = rings.front();
    const QPointF vertex = *std::min_element(ring.cbegin(), ring.cend(), [](auto a, auto b) { return a.x() < b.x(); });
    const auto from = screen(*canvas, image.size(), vertex);
    zoomAt(*canvas, from);
    const auto to = from - QPoint(7, 0);
    mouse(*canvas, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    mouse(*canvas, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    mouse(*canvas, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(change.size(), 1);
    QVERIFY(canvas->grab().save(run.filePath("vertex-edit.png")));
    button(window, "approveContour")->click();
    Driver::saveKey(canvas);
    const auto edited = restore(output, source);
    QVERIFY(edited[0].contourApproved && edited[0].contour != inferred[0].contour);
    QVERIFY(edited[1].contour.isEmpty() && edited[1].approved);
    QCOMPARE(edited[1].bounds, inferred[1].bounds);
    // An in-flight regeneration must yield to a hand edit even if it finishes
    // before the user adds the first point.
    button(window, "generateContour")->click();
    button(window, "drawContour")->click();
    canvas->fit();
    const auto &outline = edited[0].contour.front();
    for (int part = 0; part < 3; ++part)
        click(*canvas, screen(*canvas, image.size(), outline[part * outline.size() / 6]));
    QVERIFY(window.grab().save(run.filePath("draft-edit.png")));
    QTest::keyClick(canvas, Qt::Key_Escape);
    QTRY_VERIFY_WITH_TIMEOUT(button(window, "generateContour")->isEnabled(), 60000);
    QVERIFY(list->item(0)->text().contains("Contour Confirmed"));
    QVERIFY(window.close());

    Window reopened(config);
    reopened.show();
    QVERIFY(Driver::openTask(reopened, false, source, output, {}));
    list = reopened.findChild<QListWidget *>("annotations");
    QCOMPARE(list->count(), 2);
    QVERIFY(list->item(0)->text().contains("Contour Confirmed"));
    QVERIFY(list->item(1)->text().contains("Contour Needed"));
    QVERIFY(reopened.grab().save(run.filePath("restored.png")));
    QVERIFY(exportFrom(reopened, output, "exportYoloSegmentation", "yolo-segmentation"));
    QVERIFY(exportFrom(reopened, output, "exportCocoSegmentation", "coco-segmentation"));
    const auto project = QDir(output).filePath(".aida/yolo");
    const auto entries = QDir(project).entryList({"*.json"}, QDir::Files);
    QCOMPARE(entries.size(), 1);
    QFile::copy(QDir(project).filePath(entries.front()), run.filePath("saved-state.json"));
    run.setAutoRemove(false);
    qInfo().noquote() << run.path();
}
