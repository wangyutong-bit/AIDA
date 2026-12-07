#include "folder_check.h"
#include "mock_vision.h"
#include "window_driver.h"

#include "../src/canvas.h"
#include "../src/window.h"

#include <QComboBox>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QScrollBar>
#include <QStyleOptionSlider>
#include <QTest>

namespace {
using namespace Driver;
const QStringList classes{"car", "Person", "traffic light"};

QString text(Window &window, const char *name)
{
    return window.findChild<QLabel *>(name)->text();
}
}

void FolderCheck::resume_data() { workflow_data(); }

void FolderCheck::resume()
{
    QFETCH(QString, format);
    const bool yolo = format == QStringLiteral("YOLO");
    QTemporaryDir dir;
    const QDir output(dir.filePath("output"));
    const auto photos = dir.filePath("photos");
    QVERIFY(dir.isValid() && fixture(photos, {1, 2, 10, 21}) && QDir().mkpath(output.path()));
    MockVision server;
    QVERIFY(setup(server));

    {
        Window window(configPath_);
        window.show();
        QVERIFY(openTask(window, true, photos, output.path(), format, classes.join(u'\n')));
        auto *approve = window.findChild<QPushButton *>("approveAll");
        auto *save = window.findChild<QPushButton *>("saveImage");
        QTRY_COMPARE(server.images(), (QList<int>{1}));
        server.reply(0, {QJsonObject{{"label", "car"}, {"bbox_2d", QJsonArray{100, 150, 350, 550}}}});
        QTRY_VERIFY(approve->isVisible());
        approve->click();
        save->click();
        QCOMPARE(text(window, "imageProgress"), QStringLiteral("2 / 4"));
        QTRY_COMPARE(server.images(), (QList<int>{1, 2}));
        server.reply(1, {});
        QTRY_COMPARE(text(window, "visionStatus"), QStringLiteral("识别完成"));
        QCOMPARE(text(window, "emptyReview"), QStringLiteral("未检测到目标"));
        approve->click();
        QCOMPARE(text(window, "emptyReview"), QStringLiteral("已人工确认无目标"));
        save->click();
        QCOMPARE(text(window, "imageProgress"), QStringLiteral("3 / 4"));
        QCOMPARE(text(window, "saveProgress"), QStringLiteral("已保存 2 / 4"));
        QTRY_COMPARE(server.images(), (QList<int>{1, 2, 10}));
        QVERIFY(window.close());
    }

    const auto first = records(output, format, "1");
    const auto second = records(output, format, "2");
    QVERIFY(yolo ? first.startsWith("0 ") : first.contains("\"category_id\":1"));
    {
        Window window(configPath_);
        window.show();
        QVERIFY(openTask(window, true, photos, output.path(), {}));
        QCOMPARE(text(window, "filename"), QStringLiteral("10.png"));
        QCOMPARE(text(window, "imageProgress"), QStringLiteral("3 / 4"));
        QCOMPARE(text(window, "saveProgress"), QStringLiteral("已保存 2 / 4"));
        auto *choices = window.findChild<QComboBox *>("suggestions");
        QCOMPARE(choices->count(), classes.size() + 1);
        for (int i = 0; i < classes.size(); ++i)
            QCOMPARE(choices->itemText(i + 1), classes.at(i));
        QTRY_COMPARE(server.images(), (QList<int>{1, 2, 10, 10}));

        auto *previous = window.findChild<QPushButton *>("previousImage");
        auto *list = window.findChild<QListWidget *>("annotations");
        previous->click();
        QCOMPARE(text(window, "visionStatus"), QStringLiteral("已恢复标注"));
        QCOMPARE(text(window, "emptyReview"), QStringLiteral("已人工确认无目标"));
        QCOMPARE(list->count(), 0);
        QVERIFY(!window.findChild<QPushButton *>("approveAll")->isVisible());
        previous->click();
        QCOMPARE(text(window, "visionStatus"), QStringLiteral("已恢复标注"));
        QCOMPARE(list->count(), 1);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("car  ·  已确认")));
        auto *canvas = window.findChild<Canvas *>();
        QVERIFY(!window.findChild<QPushButton *>("editBox"));
        auto *menu = boxMenu(window, *canvas, screenPoint(*canvas, {54, 40}));
        QVERIFY(menu);
        QCOMPARE(list->currentRow(), 0);
        auto *move = action(menu, QStringLiteral("移动框"));
        QVERIFY(move && move->isEnabled());
        QSignalSpy moved(canvas, &Canvas::boxMoved);
        menu->hide();
        move->trigger();
        QTest::mousePress(canvas, Qt::LeftButton, {}, screenPoint(*canvas, {54, 40}));
        const auto movedCenter = screenPoint(*canvas, {59, 45});
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, movedCenter);
        QCOMPARE(moved.size(), 1);
        menu = boxMenu(window, *canvas, movedCenter);
        QVERIFY(menu);
        auto *rename = action(menu, QStringLiteral("修改类别"));
        QVERIFY(pickClass(window, classes, QStringLiteral("traffic light"), [&] {
            menu->hide();
            rename->trigger();
        }));
        QVERIFY(window.findChild<QPushButton *>("saveImage")->isEnabled());
        window.activateWindow();
        canvas->setFocus();
        QTest::qWait(60);
        QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(text(window, "imageProgress"), QStringLiteral("2 / 4"));
        QCOMPARE(text(window, "saveProgress"), QStringLiteral("已保存 2 / 4"));
        const auto revised = records(output, format, "1");
        QVERIFY(yolo ? revised.startsWith("2 ") : revised.contains("\"category_id\":3"));
        QCOMPARE(records(output, format, "2"), second);

        const auto start = screenPoint(*canvas, {140, 62});
        const auto end = screenPoint(*canvas, {202, 98});
        const auto center = screenPoint(*canvas, {171, 80});
        const auto add = [&] {
            QTest::mousePress(canvas, Qt::LeftButton, {}, start);
            return pickClass(window, classes, QStringLiteral("car"), [&] {
                QTest::mouseRelease(canvas, Qt::LeftButton, {}, end);
            });
        };
        const auto remove = [&] {
            auto *context = boxMenu(window, *canvas, center);
            if (!context)
                return false;
            auto *deleteBox = action(context, QStringLiteral("删除框"));
            context->hide();
            deleteBox->trigger();
            return true;
        };

        previous->click();
        QVERIFY(add());
        QCOMPARE(list->count(), 2);
        const auto added = records(output, format, "1");
        QVERIFY(yolo ? added.split('\n').size() == 3 : added.contains("\"category_id\":1"));
        QCOMPARE(text(window, "imageProgress"), QStringLiteral("1 / 4"));
        QVERIFY(remove());
        QCOMPARE(list->count(), 1);
        const auto remaining = records(output, format, "1");
        QVERIFY(yolo ? remaining == revised : remaining.contains("\"category_id\":3") && !remaining.contains("\"category_id\":1"));
        QCOMPARE(records(output, format, "2"), second);

        window.findChild<QPushButton *>("nextImage")->click();
        QVERIFY(add());
        QCOMPARE(list->count(), 1);
        const auto only = records(output, format, "2");
        QVERIFY(yolo ? only.startsWith("0 ") : only.contains("\"category_id\":1"));
        QVERIFY(remove());
        QCOMPARE(list->count(), 0);
        QCOMPARE(records(output, format, "2"), only);
        window.findChild<QPushButton *>("approveAll")->click();
        QCOMPARE(records(output, format, "2"), second);
        QCOMPARE(records(output, format, "1"), remaining);
        QCOMPARE(text(window, "imageProgress"), QStringLiteral("2 / 4"));
        QCOMPARE(text(window, "saveProgress"), QStringLiteral("已保存 2 / 4"));
        QCOMPARE(server.images().count(1), 1);
        QCOMPARE(server.images().count(2), 1);
        QVERIFY(window.close());
    }

    Output finish(output.path(), yolo ? DatasetFormat::Yolo : DatasetFormat::Coco, classes);
    QString error;
    for (const auto name : {"10.png", "21.png"}) {
        const auto source = QDir(photos).filePath(QString::fromLatin1(name));
        QVERIFY2(finish.save(source, readImage(source), {}, &error), qPrintable(error));
    }
    const auto before = server.images();
    Window complete(configPath_);
    complete.show();
    QVERIFY(openTask(complete, true, photos, output.path(), {}));
    QCOMPARE(text(complete, "filename"), QStringLiteral("21.png"));
    QCOMPARE(text(complete, "saveProgress"), QStringLiteral("已保存 4 / 4"));
    QTest::qWait(150);
    QCOMPARE(server.images(), before);
    qInfo() << format << "requests after reopening:" << before;
}

void FolderCheck::resumeCollision()
{
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(photos, {1, 2}) && QDir().mkpath(output));
    const auto first = QDir(photos).filePath("1.png");
    const auto second = QDir(photos).filePath("1.bmp");
    const auto firstImage = readImage(first);
    const auto secondImage = readImage(QDir(photos).filePath("2.png"));
    QVERIFY(secondImage.save(second));
    QString error;
    const Annotation box{QRectF(20, 22, 40, 42), QStringLiteral("car"), true};
    Output writer(output, DatasetFormat::Yolo, classes);
    QVERIFY2(writer.save(first, firstImage, {box}, &error), qPrintable(error));
    QVERIFY2(writer.save(second, secondImage, {}, &error), qPrintable(error));

    Output reopened(output, DatasetFormat::Yolo, {});
    SavedBoxes boxes;
    const std::atomic_bool stop{false};
    QVERIFY2(reopened.restore({second, first}, boxes, stop, &error), qPrintable(error));
    QCOMPARE(reopened.classes(), classes);
    QCOMPARE(boxes.size(), 2);
    QVERIFY(boxes.value(second).boxes.isEmpty());
    QCOMPARE(boxes.value(first).boxes.size(), 1);
    QVERIFY(boxes.value(first).boxes.front().approved);
    QVERIFY2(reopened.save(first, firstImage, {}, &error), qPrintable(error));
    QCOMPARE(QDir(output + QStringLiteral("/labels")).entryList(QDir::Files).size(), 2);
    QCOMPARE(QDir(output + QStringLiteral("/images")).entryList(QDir::Files).size(), 2);
}

void FolderCheck::resumeSourceIdentity()
{
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const auto other = dir.filePath("other");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(photos, {1}) && fixture(other, {1}) && QDir().mkpath(output));
    const auto first = QDir(photos).filePath("1.png");
    const auto duplicate = QDir(photos).filePath("1.bmp");
    const auto unrelated = QDir(other).filePath("1.png");
    const auto picture = readImage(first);
    QVERIFY(picture.save(duplicate));
    QString error;
    const Annotation box{QRectF(20, 22, 40, 42), QStringLiteral("car"), true};
    Output writer(output, DatasetFormat::Yolo, classes);
    QVERIFY2(writer.save(first, picture, {box}, &error), qPrintable(error));
    Output reopened(output, DatasetFormat::Yolo, {});
    SavedBoxes boxes;
    const std::atomic_bool stop{false};
    QVERIFY2(reopened.restore({unrelated, duplicate, first}, boxes, stop, &error), qPrintable(error));
    QCOMPARE(boxes.size(), 1);
    QVERIFY(boxes.contains(first));
    QVERIFY2(reopened.save(unrelated, picture, {}, &error), qPrintable(error));
    QVERIFY2(reopened.save(duplicate, picture, {{QRectF(2, 3, 12, 15), "Person", true}}, &error), qPrintable(error));

    Output reopenedAgain(output, DatasetFormat::Yolo, {});
    boxes.clear();
    QVERIFY2(reopenedAgain.restore({unrelated, duplicate, first}, boxes, stop, &error), qPrintable(error));
    QCOMPARE(boxes.size(), 3);
    QVERIFY(boxes.value(unrelated).boxes.isEmpty());
    QCOMPARE(boxes.value(duplicate).boxes.front().label, QStringLiteral("Person"));
    QCOMPARE(boxes.value(first).boxes.front().label, QStringLiteral("car"));

    // Simulate an export from an older release with no source identity.
    QVERIFY(picture.save(QDir(output).filePath("images/1.png")));
    Output legacy(output, DatasetFormat::Yolo, {});
    boxes.clear();
    QVERIFY2(legacy.restore({duplicate, first}, boxes, stop, &error), qPrintable(error));
    QVERIFY(boxes.contains(duplicate));
    QVERIFY(!boxes.contains(first));
}

void FolderCheck::orphanedCoco()
{
    QTemporaryDir dir;
    const auto original = dir.filePath("original");
    const auto replacement = dir.filePath("replacement");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(original, {1}) && QDir().mkpath(replacement) && QDir().mkpath(output));
    const auto first = QDir(original).filePath("1.png");
    const auto second = QDir(replacement).filePath("1.png");
    QImage picture(130, 90, QImage::Format_RGB32);
    picture.fill(Qt::blue);
    QVERIFY(picture.save(second));
    QString error;
    Output writer(output, DatasetFormat::Coco, classes);
    const Annotation box{QRectF(20, 22, 40, 42), QStringLiteral("car"), true};
    QVERIFY2(writer.save(first, readImage(first), {box}, &error), qPrintable(error));
    const QDir dataset(output);
    const auto originalLabels = records(dataset, "COCO", "1");
    QVERIFY(!originalLabels.isEmpty());
    QVERIFY(QFile::remove(dataset.filePath("images/1.png")));

    Output reopened(output, DatasetFormat::Coco, {});
    QVERIFY2(reopened.save(second, picture, {}, &error), qPrintable(error));
    QCOMPARE(records(dataset, "COCO", "1"), originalLabels);
    QVERIFY(!QFile::exists(dataset.filePath("images/1.png")));
    const auto data = QJsonDocument::fromJson(read(dataset.filePath("annotations.json"))).object();
    const auto images = data.value("images").toArray();
    QCOMPARE(images.size(), 2);
    const auto added = images.last().toObject();
    QCOMPARE(added.value("width").toInt(), picture.width());
    QCOMPARE(added.value("height").toInt(), picture.height());
    QCOMPARE(readImage(dataset.filePath(added.value("file_name").toString())).pixelColor(0, 0), QColor(Qt::blue));
    Output yolo(output, DatasetFormat::Yolo, {});
    QVERIFY2(yolo.save(second, picture, {}, &error), qPrintable(error));
    QVERIFY(!QFile::exists(dataset.filePath("images/1.png")));
    QCOMPARE(records(dataset, "COCO", "1"), originalLabels);
}

void FolderCheck::legacySourceConfirmation()
{
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(photos, {1}) && QDir().mkpath(output));
    const auto source = QDir(photos).filePath("1.png");
    const auto picture = readImage(source);
    Output writer(output, DatasetFormat::Yolo, {"car"});
    QString error;
    const Annotation box{QRectF(20, 22, 40, 42), QStringLiteral("car"), true};
    QVERIFY2(writer.save(source, picture, {box}, &error), qPrintable(error));
    QVERIFY(picture.save(QDir(output).filePath("images/1.png")));
    const auto oldLabels = records(QDir(output), "YOLO", "1");
    MockVision server;
    QVERIFY(setup(server));
    {
        Window window(configPath_);
        window.show();
        QVERIFY(openTask(window, true, photos, output, {}, {}, CancelAt::None, false, LegacySource::Different));
        QCOMPARE(text(window, "saveProgress"), QStringLiteral("已保存 0 / 1"));
        QTRY_COMPARE(server.images(), (QList<int>{1}));
        server.reply(0, {});
        auto *approve = window.findChild<QPushButton *>("approveAll");
        QTRY_VERIFY(approve->isVisible());
        approve->click();
        window.findChild<QPushButton *>("saveImage")->click();
        QCOMPARE(records(QDir(output), "YOLO", "1"), oldLabels);
    }
    // With only the original export in view, accepting restores its reviewed boxes.
    const auto confirmedOutput = dir.filePath("confirmed");
    QVERIFY(QDir().mkpath(confirmedOutput));
    Output confirmed(confirmedOutput, DatasetFormat::Yolo, {"car"});
    QVERIFY2(confirmed.save(source, picture, {box}, &error), qPrintable(error));
    QVERIFY(picture.save(QDir(confirmedOutput).filePath("images/1.png")));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, photos, confirmedOutput, {}, {}, CancelAt::None, false, LegacySource::Original));
    QCOMPARE(text(window, "saveProgress"), QStringLiteral("已保存 1 / 1"));
    QCOMPARE(window.findChild<QListWidget *>("annotations")->count(), 1);
}

void FolderCheck::repairEmptyTask()
{
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(photos, {1}) && QDir().mkpath(output));
    const auto input = QDir(photos).filePath("1.png");
    Output writer(output, DatasetFormat::Yolo, {});
    QString error;
    QVERIFY2(writer.save(input, readImage(input), {}, &error), qPrintable(error));
    MockVision server;
    QVERIFY(setup(server));
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, photos, output, "YOLO", "car"));
    QCOMPARE(text(window, "saveProgress"), QStringLiteral("已保存 1 / 1"));
    auto *canvas = window.findChild<Canvas *>();
    QTest::mousePress(canvas, Qt::LeftButton, {}, screenPoint(*canvas, {30, 35}));
    QVERIFY(pickClass(window, {"car"}, "car", [&] {
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, screenPoint(*canvas, {80, 70}));
    }));
    QVERIFY(records(QDir(output), "YOLO", "1").startsWith("0 "));
}

void FolderCheck::scrollBar()
{
    const auto path = settings_.filePath("scroll-config.json");
    QVERIFY(VisionClient(nullptr, path).saveUi(QStringLiteral("en"), true).isEmpty());
    Window window(path);
    window.show();
    auto *list = window.findChild<QListWidget *>("annotations");
    for (int i = 1; i <= 93; ++i)
        list->addItem(QStringLiteral("%1  house  ·  已确认").arg(i));
    auto *bar = list->verticalScrollBar();
    QTRY_VERIFY(bar->isVisible() && bar->maximum() > 0);
    QCOMPARE(list->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
    QStyleOptionSlider option;
    option.initFrom(bar);
    option.orientation = Qt::Vertical;
    option.minimum = bar->minimum();
    option.maximum = bar->maximum();
    option.pageStep = bar->pageStep();
    const auto rect = bar->style()->subControlRect(QStyle::CC_ScrollBar, &option, QStyle::SC_ScrollBarAddLine, bar);
    QVERIFY(rect.isEmpty());
    const auto image = bar->grab().toImage();
    const auto x = image.width() / 2;
    bool styled = false;
    for (int y = 0; y < image.height(); ++y)
        styled = styled || image.pixelColor(x, y) == QColor("#8a88a1");
    QVERIFY(styled);
}
