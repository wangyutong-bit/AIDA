#include "folder_check.h"
#include "mock_vision.h"
#include "window_driver.h"

#include "../src/canvas.h"
#include "../src/welcome.h"
#include "../src/window.h"

#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QGraphicsOpacityEffect>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QScopeGuard>
#include <QSequentialAnimationGroup>
#include <QSettings>
#include <QTest>

namespace {
QJsonObject settings(const QString &path)
{
    return QJsonDocument::fromJson(Driver::read(path)).object();
}

QJsonObject prediction(const QString &label)
{
    return {{QStringLiteral("label"), label}, {QStringLiteral("bbox_2d"), QJsonArray{120, 160, 500, 620}}};
}

void chooseLanguage(Window &window, const char *name)
{
    auto *action = window.findChild<QAction *>(QStringLiteral("language_") + QString::fromLatin1(name));
    Q_ASSERT(action);
    action->trigger();
}
}

void FolderCheck::welcome()
{
    using namespace Driver;
    QSettings().clear();
    const QLocale locale;
    QLocale::setDefault(QLocale(QStringLiteral("zh_CN")));
    const auto restoreLocale = qScopeGuard([locale] { QLocale::setDefault(locale); });
    const QString previewDir = qEnvironmentVariable("AIDA_WELCOME_PREVIEW_DIR");
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(photos, {1, 2}) && QDir().mkpath(output));
    const auto path = dir.filePath("aida-config.json");
    {
        Window first(path);
        first.setAttribute(Qt::WA_DontShowOnScreen, !previewDir.isEmpty());
        QVERIFY(!settings(path).value("welcomeShown").toBool());
        first.show();
        auto *panel = first.findChild<QWidget *>("welcome");
        auto *open = first.findChild<QPushButton *>("welcomeOpen");
        auto *language = first.findChild<QPushButton *>("languageMenu");
        auto *title = first.findChild<QLabel *>("welcomeTitle");
        auto *wordmark = first.findChild<QLabel *>("welcomeWordmark");
        QVERIFY(panel && panel->isVisible() && title && wordmark);
        QCOMPARE(title->accessibleName(), QStringLiteral("hello AIDA"));
        QCOMPARE(title->text(), QStringLiteral("hello"));
        QVERIFY(!wordmark->pixmap().isNull());
        QVERIFY(open && open->isVisible() && open->isEnabled());
        QVERIFY(language && language->isVisible() && language->isEnabled());
        QCOMPARE(open->text(), QStringLiteral("Open"));
        QCOMPARE(language->text(), QStringLiteral("English"));
        QCOMPARE(open->menu()->actions().at(0)->text(), QStringLiteral("Open Image…"));
        QCOMPARE(open->menu()->actions().at(1)->text(), QStringLiteral("Open Folder…"));
        QCOMPARE(open->menu()->actions().at(0), first.findChild<QAction *>("openImage"));
        QCOMPARE(open->menu()->actions().at(1), first.findChild<QAction *>("openFolder"));
        for (const auto *action : open->menu()->actions())
            QVERIFY(!action->icon().isNull());
        QCOMPARE(first.findChild<QSequentialAnimationGroup *>()->duration(), 1500);
        QVERIFY(settings(path).value("welcomeShown").toBool());
        QCOMPARE(settings(path).value("language").toString(), QStringLiteral("en"));
        QVERIFY(!openTask(first, false, photos, output, {}, {}, CancelAt::Input));
        QVERIFY(panel->isVisible());
        const auto *opacity = qobject_cast<QGraphicsOpacityEffect *>(wordmark->graphicsEffect());
        QVERIFY(opacity);
        QTRY_COMPARE_WITH_TIMEOUT(opacity->opacity(), qreal(1), 2500);
        if (!previewDir.isEmpty()) {
            QVERIFY(first.grab().save(QDir(previewDir).filePath("welcome-1160.png")));
            auto *menu = open->menu();
            menu->popup(open->mapToGlobal(QPoint(0, open->height())));
            QTRY_VERIFY(menu->isVisible());
            QVERIFY(menu->grab().save(QDir(previewDir).filePath("open-menu.png")));
            menu->hide();
        }
        QVERIFY(first.close());
    }
    {
        Window second(path);
        second.show();
        QVERIFY(!second.findChild<QWidget *>("welcome"));
        QVERIFY(second.findChild<Canvas *>()->isVisible());
    }
    {
        Window first(dir.filePath("other-config.json"));
        first.setAttribute(Qt::WA_DontShowOnScreen, !previewDir.isEmpty());
        first.resize(first.minimumSize());
        first.show();
        auto *panel = first.findChild<QWidget *>("welcome");
        QVERIFY(panel && panel->isVisible());
        const auto *title = panel->findChild<QLabel *>("welcomeTitle");
        const auto center = title->mapTo(panel, title->rect().center());
        QVERIFY(center.y() < panel->height() / 2);
        if (!previewDir.isEmpty()) {
            static_cast<Welcome *>(panel)->finish();
            QVERIFY(first.grab().save(QDir(previewDir).filePath("welcome-900.png")));
        }
        QVERIFY(openTask(first, true, photos, output, QStringLiteral("YOLO"), QStringLiteral("traffic light")));
        QVERIFY(first.findChild<Canvas *>()->isVisible());
        QTRY_VERIFY(!first.findChild<QWidget *>("welcome"));
        QVERIFY(first.findChild<QPushButton *>("manualReview")->isVisible());
        QVERIFY(first.close());
    }
    QAction image;
    QAction folder;
    Welcome staticTitle(&image, &folder);
    auto *timeline = staticTitle.findChild<QSequentialAnimationGroup *>();
    const auto *hello = staticTitle.findChild<QLabel *>("welcomeTitle");
    const auto *wordmark = staticTitle.findChild<QLabel *>("welcomeWordmark");
    const auto *helloEffect = qobject_cast<QGraphicsOpacityEffect *>(hello->graphicsEffect());
    const auto *effect = qobject_cast<QGraphicsOpacityEffect *>(wordmark->graphicsEffect());
    QVERIFY(timeline && helloEffect && effect);
    staticTitle.start(true);
    timeline->setCurrentTime(375);
    QVERIFY(helloEffect->opacity() > 0);
    QCOMPARE(effect->opacity(), qreal(0));
    timeline->setCurrentTime(1100);
    QCOMPARE(helloEffect->opacity(), qreal(1));
    QVERIFY(effect->opacity() > 0 && effect->opacity() < 1);
    staticTitle.start(false);
    QCOMPARE(timeline->state(), QAbstractAnimation::Stopped);
    QCOMPARE(effect->opacity(), qreal(1));
}

void FolderCheck::languageDuringReview()
{
    using namespace Driver;
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const QDir output(dir.filePath("output"));
    QVERIFY(dir.isValid() && fixture(photos, {1, 2, 10, 21}) && QDir().mkpath(output.path()));
    MockVision server;
    QVERIFY(setup(server));
    const auto original = settings(configPath_);
    {
        Window window(configPath_);
        window.show();
        auto *menu = window.findChild<QPushButton *>("languageMenu");
        auto *ai = window.findChild<QPushButton *>("visionSettings");
        chooseLanguage(window, "en");
        QTRY_COMPARE(ai->text(), QStringLiteral("AI Settings"));
        QCOMPARE(menu->menu()->actions().at(0)->text(), QStringLiteral("English"));
        QCOMPARE(menu->menu()->actions().at(1)->text(), QStringLiteral("简体中文"));
        QVERIFY(menu->menu()->actions().at(0)->isChecked());
        QVERIFY(openTask(window, true, photos, output.path(), QStringLiteral("YOLO"),
                         QStringLiteral("person\ntraffic light")));
        auto *status = window.findChild<QLabel *>("visionStatus");
        QTRY_COMPARE(server.images(), (QList<int>{1}));
        QCOMPARE(status->text(), QStringLiteral("Detecting…"));
        chooseLanguage(window, "zh_CN");
        QTRY_COMPARE(status->text(), QStringLiteral("识别中"));
        QCOMPARE(menu->text(), QStringLiteral("简体中文"));
        QVERIFY(menu->menu()->actions().at(1)->isChecked());
        QCOMPARE(server.images(), (QList<int>{1}));
        server.reply(0, {prediction("traffic light")});

        auto *list = window.findChild<QListWidget *>("annotations");
        auto *choices = window.findChild<QComboBox *>("suggestions");
        auto *canvas = window.findChild<Canvas *>();
        auto *prompt = window.findChild<QLineEdit *>("instruction");
        auto *save = window.findChild<QPushButton *>("saveImage");
        QTRY_COMPARE(server.images(), (QList<int>{1, 2}));
        QCOMPARE(status->text(), QStringLiteral("识别完成"));
        choices->setCurrentIndex(choices->findData("traffic light"));
        list->setCurrentRow(0);
        const QRectF moved(40, 25, 84, 35);
        emit canvas->boxMoved(0, moved);
        prompt->setText(QStringLiteral("原始指令 traffic light"));
        window.findChild<QPushButton *>("approveAll")->click();
        QVERIFY(save->isEnabled());
        chooseLanguage(window, "en");
        QTRY_COMPARE(save->text(), QStringLiteral("Save"));
        QCOMPARE(status->text(), QStringLiteral("Detection Complete"));
        QCOMPARE(window.findChild<QLabel *>("filename")->text(), QStringLiteral("1.png"));
        QCOMPARE(choices->currentData().toString(), QStringLiteral("traffic light"));
        QCOMPARE(list->currentRow(), 0);
        QCOMPARE(prompt->text(), QStringLiteral("原始指令 traffic light"));
        QVERIFY(list->item(0)->text().contains(QStringLiteral("traffic light  ·  Confirmed")));
        QVERIFY(save->isEnabled());
        QCOMPARE(server.images(), (QList<int>{1, 2}));
        server.reply(1, {prediction("person")});
        canvas->setFocus();
        QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(window.findChild<QLabel *>("filename")->text(), QStringLiteral("2.png"));
        QTRY_COMPARE(list->count(), 1);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("person  ·  Pending")));
        QCOMPARE(read(output.filePath("labels/1.txt")), QByteArray("1 0.34166667 0.35416667 0.35000000 0.29166667\n"));
        chooseLanguage(window, "zh_CN");
        QTRY_COMPARE(ai->text(), QStringLiteral("AI 配置"));
        const auto persisted = settings(configPath_);
        QCOMPARE(persisted.value("language").toString(), QStringLiteral("zh_CN"));
        QCOMPARE(persisted.value("profiles"), original.value("profiles"));
        QCOMPARE(persisted.value("activeProfileId"), original.value("activeProfileId"));
        QVERIFY(persisted.value("welcomeShown").toBool());
        QVERIFY(window.close());
    }
    Window restarted(configPath_);
    restarted.show();
    QCOMPARE(restarted.findChild<QPushButton *>("languageMenu")->text(), QStringLiteral("简体中文"));
    QVERIFY(!restarted.findChild<QWidget *>("welcome"));
}
