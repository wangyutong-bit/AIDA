#include "../src/dataset_files.h"
#include "../src/review_task.h"
#include "../src/dataset_write.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

namespace {
QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QImage sample()
{
    QImage image(80, 60, QImage::Format_RGB32);
    image.fill(Qt::red);
    return image;
}

Annotation person()
{
    const QPolygonF triangle{{10, 10}, {30, 10}, {30, 30}};
    return {{10, 10, 20, 20}, "person", true, {triangle}, true};
}
}

class CoreCheck : public QObject {
    Q_OBJECT
private slots:
    void reviewStates();
    void resumeContours();
    void rollback();
    void requireExplicitEmpty();
    void exportPlan();
    void staleExport();
    void conflictingCoco_data();
    void conflictingCoco();
    void withdrawAfterRename_data();
    void withdrawAfterRename();
};

void CoreCheck::reviewStates()
{
    for (const auto mode : {ReviewTask::Mode::Single, ReviewTask::Mode::Folder}) {
        ReviewTask task;
        task.open(mode, {"photo"}, {"person"}, {}, false);
        QVERIFY(task.waiting() && !task.canSave());
        task.start(0);
        QVERIFY(task.processingCurrent());
        task.cancel();
        QCOMPARE(task.state(), ReviewTask::State::Idle);
        task.start(0);
        task.complete({});
        QVERIFY(!task.canSave());
        task.current().session.approveVisible();
        QVERIFY(task.canSave());
        task.current().session.saved();
        QCOMPARE(task.savedCount(), 1);
        QVERIFY(!task.canStep(1, true, false, false));
    }
}

void CoreCheck::resumeContours()
{
    auto box = person();
    box.contour.clear();
    box.contourApproved = false;
    const SavedBoxes saved{{"a", {{box}, "one"}}, {"b", {{box}, "two"}}, {"c", {{box}, "three"}}};
    ReviewTask task;
    task.open(ReviewTask::Mode::Folder, {"a", "b", "c"}, {"person"}, saved, true);
    QCOMPARE(task.wanted(true, false), 0);
    task.start(0);
    task.complete({person()});
    const auto &session = task.current().session;
    QVERIFY(!session.boxes().first().contourApproved);
    QVERIFY(task.canSave() && session.dirty());
    task.current().session.saved();
    QCOMPARE(task.wanted(true, false), 1);
    QVERIFY(!task.canStep(1, false, false, false));
    task.start(1);
    task.complete({person()});
    QCOMPARE(task.wanted(true, false), -1);
    QVERIFY(!task.step(1, false, true, false));
    QVERIFY(task.step(1, false, false, false));
    QCOMPARE(task.wanted(true, false), 2);
    QVERIFY(!task.step(-1, false, true, false));
    QVERIFY(task.step(-1, false, false, false));
}

void CoreCheck::rollback()
{
    QTemporaryDir dir;
    const auto label = dir.filePath("label.txt");
    const auto added = dir.filePath("new.txt");
    const auto removed = dir.filePath("old.txt");
    const auto state = dir.filePath("state.json");
    QFile old(label);
    QVERIFY(old.open(QIODevice::WriteOnly));
    QCOMPARE(old.write("original"), 8);
    old.close();
    QVERIFY(QFile::copy(label, removed));

    QString error;
    DatasetFiles::WriteBatch batch(QDir(dir.path()));
    QVERIFY(batch.write(label, "changed", &error));
    QVERIFY(batch.write(added, "new", &error));
    batch.remove(removed);
    QVERIFY(batch.write(state, "review", &error));
    // Replace the final destination with a directory after staging.
    QVERIFY(QDir().mkdir(state));
    QVERIFY(!batch.commit(&error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(contents(label), QByteArray("original"));
    QVERIFY(!QFileInfo::exists(added));
    QCOMPARE(contents(removed), QByteArray("original"));
    QVERIFY(QFileInfo(state).isDir());
}

void CoreCheck::requireExplicitEmpty()
{
    QTemporaryDir directory;
    const auto path = directory.filePath("a.png");
    const auto image = sample();
    QVERIFY(image.save(path));
    Output project(directory.path(), DatasetFormat::Yolo, {"person"});
    QString error;
    QVERIFY(!project.saveContours(path, image, {}, {}, false, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(Output::existing(directory.path()).isEmpty());
    QVERIFY(project.saveContours(path, image, {}, {}, true, &error));
    SavedBoxes saved;
    QVERIFY(project.restore({path}, saved, false, &error));
    QVERIFY(saved.contains(path) && saved[path].boxes.isEmpty());
}

void CoreCheck::exportPlan()
{
    auto pending = person();
    pending.contourApproved = false;
    auto holes = person();
    holes.contour.append(QPolygonF{{23, 12}, {26, 12}, {26, 15}});
    const SavedBoxes saved{{"a", {{person(), pending}, "one", false, true}},
                           {"b", {{holes}, "two", false, true}},
                           {"c", {{pending}, "three", false, true}},
                           {"empty", {{}, "four", false, true}}};
    ReviewTask task;
    const QStringList order{"car", "Person"};
    task.open(ReviewTask::Mode::Folder, {"a", "b", "c", "empty"}, order, saved, true);
    const auto yolo = task.planExport(DatasetFormat::Yolo, order);
    QCOMPARE(yolo.classes, order);
    QCOMPARE(yolo.images.size(), 2);
    QCOMPARE(yolo.images[0].boxes.size(), 1);
    QCOMPARE(yolo.images[0].boxes[0].label, QStringLiteral("Person"));
    QCOMPARE(yolo.images[1].path, QStringLiteral("empty"));
    QCOMPARE(yolo.unsupported.size(), 1);
    const auto coco = task.planExport(DatasetFormat::Coco, order);
    QCOMPARE(coco.images.size(), 3);
    QVERIFY(coco.unsupported.isEmpty());
    QCOMPARE(coco.images[1].boxes[0].contour.size(), 2);

    task.open(ReviewTask::Mode::Single, {"a"}, {}, saved, true);
    QCOMPARE(task.planExport(DatasetFormat::Yolo, order).classes, order);
    QTemporaryDir dir;
    const auto source = dir.filePath("a.png");
    const auto image = sample();
    QVERIFY(image.save(source));
    const auto out = dir.filePath("export");
    QString error;
    const std::atomic_bool stop{true};
    QVERIFY(!exportSegmentation(out, {{source, {person()}, imageFingerprint(image)}},
                                {"person"}, DatasetFormat::Yolo, &error, &stop));
    QVERIFY(!QFileInfo::exists(out));
}

void CoreCheck::staleExport()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("source.png");
    const auto image = sample();
    QVERIFY(image.save(path));
    const auto out = dir.filePath("export");
    const QVector<DatasetImage> frames{{path, {person()}, imageFingerprint(image)}, {path, {person()}, "old pixels"}};
    QString error;
    QVERIFY(!exportDataset(out, frames, {"person"}, DatasetFormat::Yolo, &error));
    QVERIFY(!QFileInfo::exists(out));
    QVERIFY(!exportSegmentation(out, frames, {"person"}, DatasetFormat::Coco, &error));
    QVERIFY(!QFileInfo::exists(out));
}

void CoreCheck::conflictingCoco_data()
{
    QTest::addColumn<int>("id");
    QTest::addColumn<QString>("filename");
    QTest::addColumn<int>("owner");
    QTest::newRow("duplicate ID") << 1 << QStringLiteral("images/b.png") << 1;
    QTest::newRow("duplicate file") << 2 << QStringLiteral("images/a.png") << 1;
    QTest::newRow("unknown annotation owner") << 2 << QStringLiteral("images/b.png") << 3;
}

void CoreCheck::conflictingCoco()
{
    QFETCH(int, id);
    QFETCH(QString, filename);
    QFETCH(int, owner);
    QTemporaryDir dir;
    const QJsonArray images{QJsonObject{{"id", 1}, {"file_name", "images/a.png"}},
                            QJsonObject{{"id", id}, {"file_name", filename}}};
    const QJsonObject doc{{"images", images}, {"annotations", QJsonArray{QJsonObject{{"image_id", owner}}}},
                          {"categories", QJsonArray{}}};
    const auto original = QJsonDocument(doc).toJson();
    QFile file(dir.filePath("annotations.json"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(original), original.size());
    file.close();
    Output project(dir.path(), DatasetFormat::Coco, {});
    QString error;
    QVERIFY(!project.save(dir.filePath("c.png"), sample(), {person()}, &error));
    QCOMPARE(contents(file.fileName()), original);
    QVERIFY(!QFileInfo::exists(dir.filePath("images/c.png")));
}

void CoreCheck::withdrawAfterRename_data()
{
    QTest::addColumn<bool>("yolo");
    QTest::newRow("YOLO") << true;
    QTest::newRow("COCO") << false;
}

void CoreCheck::withdrawAfterRename()
{
    QFETCH(bool, yolo);
    QTemporaryDir dir;
    const auto source = dir.filePath("source.png");
    const auto image = sample();
    QVERIFY(image.save(source));
    const auto format = yolo ? DatasetFormat::Yolo : DatasetFormat::Coco;
    Output project(dir.path(), format, {"person", "car"});
    QString error;
    QVERIFY2(project.saveContours(source, image, {person()}, {}, false, &error), qPrintable(error));
    const auto rows = dir.filePath(yolo ? "segmentation/yolo/labels/source.txt" : "segmentation/coco/annotations.json");
    QVERIFY(!contents(rows).isEmpty());
    Session session;
    session.restore({person()}, true);
    session.rename(0, "car");
    QVERIFY(!session.boxes().first().contourApproved);
    QVERIFY2(project.save(source, image, session.boxes(), &error, true), qPrintable(error));
    if (yolo)
        QVERIFY(!QFileInfo::exists(rows));
    else {
        const auto data = QJsonDocument::fromJson(contents(rows)).object();
        QCOMPARE(data.value("annotations").toArray().size(), 0);
        QCOMPARE(data.value("images").toArray().size(), 0);
    }
    SavedBoxes restored;
    QVERIFY(project.restore({source}, restored, false, &error));
    QCOMPARE(restored.value(source).boxes.first().label, QStringLiteral("car"));
    QVERIFY(!restored.value(source).boxes.first().contourApproved);
}

QTEST_GUILESS_MAIN(CoreCheck)
#include "core_check.moc"
