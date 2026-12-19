#include "folder_check.h"
#include "mock_vision.h"
#include "window_driver.h"

#include "../src/api_editor.h"
#include "../src/protocol.h"
#include "../src/vision_legacy.h"
#include "../src/window.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLockFile>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

namespace {
QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool put(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
}

VisionInput sample()
{
    QImage image(120, 90, QImage::Format_RGB32);
    image.fill(MockVision::color(1));
    return VisionClient::prepare(image);
}

QJsonObject box(const QString &label)
{
    return {{QStringLiteral("label"), label}, {QStringLiteral("bbox_2d"), QJsonArray{100, 160, 490, 680}}};
}

bool restartReads(const QString &path, const QString &id, const QString &model, const QString &directory)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.start(QCoreApplication::applicationFilePath(), {"--check-ai-profile", path, id, model});
    return process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
}

void FolderCheck::aiConfig()
{
    QSettings().clear();
    QTemporaryDir dir;
    const auto path = dir.filePath("aida-config.json");
    MockVision bailian;
    MockVision qwen;
    QVERIFY(dir.isValid() && bailian.listen() && qwen.listen());
    QString qwenId;
    {
        VisionClient client(nullptr, path);
        QVERIFY(client.configError().isEmpty());
        QSignalSpy changed(&client, &VisionClient::profileChanged);
        QCOMPARE(client.saveProfile({{}, QStringLiteral("百炼"),
            {VisionProvider::DashScope, bailian.url() + "/bailian", "bailian-model"}}, "bailian-test-key"), QString{});
        QVERIFY(client.activeProfileId().isEmpty());
        QVERIFY(!client.configured());
        const auto first = client.profiles().front();
        QCOMPARE(client.activateProfile(first.id), QString{});
        QCOMPARE(changed.count(), 1);
        client.detectAllowed(sample(), {"car"});
        QTRY_COMPARE(bailian.requests().size(), 1);
        QCOMPARE(bailian.requests().front().path, "/v1/bailian");
        QCOMPARE(bailian.requests().front().model, QStringLiteral("bailian-model"));
        QCOMPARE(bailian.requests().front().authorization, "Bearer bailian-test-key");
        bailian.reply(0, {});

        QCOMPARE(client.saveProfile({{}, QStringLiteral("自建 Qwen"),
            {VisionProvider::Compatible, qwen.url() + "/qwen", "qwen-model"}}, "qwen-test-key"), QString{});
        auto spare = client.profiles().back();
        qwenId = spare.id;
        spare.name += QStringLiteral(" 备用");
        spare.config.model = QStringLiteral("qwen-edited");
        QCOMPARE(client.saveProfile(spare, {}), QString{});
        QCOMPARE(client.activeProfileId(), first.id);
        QCOMPARE(changed.count(), 1);
        spare.config.address += "/another";
        QVERIFY(!client.saveProfile(spare, {}).isEmpty());
        spare.config.address.chop(8);
        spare.config.provider = VisionProvider::OpenAI;
        QVERIFY(!client.saveProfile(spare, {}).isEmpty());

        QCOMPARE(client.activateProfile(qwenId), QString{});
        client.detectAllowed(sample(), {"car"});
        QTRY_COMPARE(qwen.requests().size(), 1);
        QCOMPARE(qwen.requests().front().path, "/v1/qwen");
        QCOMPARE(qwen.requests().front().model, QStringLiteral("qwen-edited"));
        QCOMPARE(qwen.requests().front().authorization, "Bearer qwen-test-key");
        qwen.reply(0, {});
    }

    const QByteArray original = contents(path);
    QVERIFY(original.contains(QStringLiteral("自建 Qwen").toUtf8()));
    QVERIFY(original.contains("\n    "));
    QVERIFY(!original.contains("bailian-test-key") && !original.contains("qwen-test-key"));
    const auto work = dir.filePath("other-working-directory");
    QVERIFY(QDir().mkpath(work));
    QVERIFY(restartReads(path, qwenId, "qwen-edited", work));
    {
        VisionClient reopened(nullptr, path);
        QCOMPARE(reopened.activeProfileId(), qwenId);
        QVERIFY(reopened.configured());
        QCOMPARE(reopened.profiles().size(), 2);
        QCOMPARE(reopened.config().model, QStringLiteral("qwen-edited"));
    }
    QByteArray edited = original;
    edited.replace("qwen-edited", "qwen-from-json");
    QVERIFY(put(path, edited));
    QVERIFY(restartReads(path, qwenId, "qwen-from-json", work));
    VisionClient reopened(nullptr, path);
    QCOMPARE(reopened.activeProfileId(), qwenId);
    QCOMPARE(reopened.config().model, QStringLiteral("qwen-from-json"));
    reopened.detectAllowed(sample(), {"car"});
    QTRY_COMPARE(qwen.requests().size(), 2);
    QCOMPARE(qwen.requests().back().model, QStringLiteral("qwen-from-json"));
    QCOMPARE(qwen.requests().back().authorization, "Bearer qwen-test-key");
    qwen.reply(1, {});
}

void FolderCheck::newCustomProfile_data()
{
    QTest::addColumn<bool>("anthropic");
    QTest::newRow("OpenAI") << false;
    QTest::newRow("Anthropic") << true;
}

void FolderCheck::newCustomProfile()
{
    QFETCH(bool, anthropic);
    QTemporaryDir dir;
    MockVision server;
    QVERIFY(dir.isValid() && server.listen());
    const auto path = dir.filePath("aida-config.json");
    VisionClient client(nullptr, path);
    ApiEditor editor(client, {}, nullptr);
    editor.show();
    auto *provider = editor.findChild<QComboBox *>("visionProvider");
    auto *model = editor.findChild<QLineEdit *>("visionModel");
    auto *format = editor.findChild<QComboBox *>("visionApi");
    QVERIFY(provider && model && model->isVisible() && format && !format->isEnabled());
    const int builtIn = provider->currentIndex();
    const auto claude = provider->findData(static_cast<int>(VisionProvider::Anthropic));
    QVERIFY(claude >= 0);
    provider->setCurrentIndex(claude);
    QVERIFY(!format->isEnabled());
    QCOMPARE(format->currentData().toInt(), static_cast<int>(VisionApi::AnthropicMessages));
    QCOMPARE(Protocol::url(providerDefaults(VisionProvider::Anthropic)).path(), QStringLiteral("/v1/messages"));
    QCOMPARE(Protocol::url(providerDefaults(VisionProvider::OpenRouter)).path(), QStringLiteral("/api/v1/chat/completions"));
    QCOMPARE(Protocol::url(providerDefaults(VisionProvider::SiliconFlow)).path(), QStringLiteral("/v1/chat/completions"));
    const int custom = provider->findData(static_cast<int>(VisionProvider::Compatible));
    QVERIFY(custom >= 0);
    provider->setCurrentIndex(custom);
    QVERIFY(model->isVisible());
    QVERIFY(format->isEnabled());
    QCOMPARE(format->count(), 2);
    provider->setCurrentIndex(builtIn);
    QVERIFY(model->isVisible());
    provider->setCurrentIndex(custom);
    const auto api = anthropic ? VisionApi::AnthropicMessages : VisionApi::OpenAIChat;
    format->setCurrentIndex(format->findData(static_cast<int>(api)));
    editor.findChild<QLineEdit *>("visionProfileName")->setText("Custom vision");
    editor.findChild<QLineEdit *>("visionAddress")->setText(server.url());
    editor.findChild<QLineEdit *>("visionKey")->setText("fixture-key");
    model->setText("custom-vision-v1");
    editor.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
    QCOMPARE(editor.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(client.profiles().size(), 1);
    const auto profile = client.profiles().front();
    QCOMPARE(profile.config.model, QStringLiteral("custom-vision-v1"));
    QCOMPARE(profile.config.api(), api);
    QCOMPARE(client.activateProfile(profile.id), QString{});
    VisionClient reopened(nullptr, path);
    QVERIFY(reopened.configured());
    QCOMPARE(reopened.config().api(), api);
    auto changed = profile;
    changed.config.customApi = anthropic ? VisionApi::OpenAIChat : VisionApi::AnthropicMessages;
    QVERIFY(!reopened.saveProfile(changed, {}).isEmpty());

    QVector<Annotation> detections;
    connect(&reopened, &VisionClient::boxesReady, this,
            [&](const QVector<Annotation> &boxes) { detections = boxes; });
    reopened.detectAllowed(sample(), {"car"});
    QTRY_COMPARE(server.images(), (QList<int>{1}));
    const auto request = server.requests().front();
    QCOMPARE(request.path, anthropic ? "/v1/messages" : "/v1/chat/completions");
    QCOMPARE(request.authorization, anthropic ? "" : "Bearer fixture-key");
    QCOMPARE(request.anthropicKey, anthropic ? "fixture-key" : "");
    QCOMPARE(request.anthropicVersion, anthropic ? "2023-06-01" : "");
    const auto imagePart = request.body.value("messages").toArray().first().toObject()
        .value("content").toArray().first().toObject();
    QCOMPARE(imagePart.value("type").toString(), anthropic ? QStringLiteral("image") : QStringLiteral("image_url"));
    const auto payload = QString::fromUtf8(QJsonDocument(QJsonObject{{"objects", QJsonArray{box("car")}}}).toJson());
    if (anthropic) {
        QCOMPARE(request.body.value("max_tokens").toInt(), 4096);
        QCOMPARE(imagePart.value("source").toObject().value("media_type").toString(), QStringLiteral("image/jpeg"));
        const QJsonArray blocks{QJsonObject{{"type", "thinking"}, {"text", "ignore"}},
                                QJsonObject{{"type", "text"}, {"text", payload.left(15)}},
                                QJsonObject{{"type", "text"}, {"text", payload.mid(15)}}};
        server.replyJson(0, {{"content", blocks}, {"stop_reason", "end_turn"}});
        QVERIFY(Protocol::reply({{"content", blocks}, {"stop_reason", "max_tokens"}}, api).truncated);
    } else {
        server.replyContent(0, payload);
    }
    QTRY_COMPARE(detections.size(), 1);
    QCOMPARE(detections.front().label, QStringLiteral("car"));
}

void FolderCheck::deepSeekVisionModel()
{
    QTemporaryDir dir;
    VisionClient client(nullptr, dir.filePath("settings.json"));
    QVERIFY(dir.isValid());
    VisionConfig profile{VisionProvider::Compatible, "https://api.deepseek.com", "deepseek-v4-pro"};
    QVERIFY(Protocol::knownTextOnly(profile));
    QCOMPARE(client.saveProfile({{}, "DeepSeek", profile}, "fixture-key"), QString{});
    QCOMPARE(client.activateProfile(client.profiles().front().id), QString{});
    QString failure;
    connect(&client, &VisionClient::failed, this, [&failure](const Notice &message) { failure = message.text(); });
    client.detectAllowed(sample(), {"person"});
    QVERIFY(failure.contains("deepseek-flash"));

    ApiEditor editor(client, client.profiles().front(), nullptr);
    editor.show();
    auto *hint = editor.findChild<QLabel *>("visionModelHint");
    QVERIFY(hint && hint->isVisible());
    editor.findChild<QLineEdit *>("visionModel")->setText("deepseek-flash");
    QVERIFY(hint->isHidden());
    profile.model = QStringLiteral("deepseek-flash");
    QVERIFY(!Protocol::knownTextOnly(profile));
    QVERIFY(Protocol::body(profile, "test", sample().jpeg, false).value("messages").isArray());
    profile.model = QStringLiteral("deepseek-v4-pro");
    profile.address = QStringLiteral("https://example.org/v1");
    QVERIFY(!Protocol::knownTextOnly(profile));
}

void FolderCheck::aiConfigMigration()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("aida-config.json");
    MockVision server;
    QVERIFY(dir.isValid() && server.listen());
    QSettings old;
    old.clear();
    const VisionProfile legacy{"old-profile", QStringLiteral("旧版自建"),
                               {VisionProvider::Compatible, server.url(), "migrated-model"}};
    const auto encrypted = VisionKeys::seal(legacy, "old-test-key");
    QVERIFY(!encrypted.isEmpty());
    old.setValue("vision/profiles/old-profile", QVariantMap{{"name", legacy.name}, {"provider", 3},
        {"address", legacy.config.address}, {"model", legacy.config.model}, {"key", encrypted}});
    old.setValue("vision/profiles/backup", QVariantMap{{"name", "Backup"}, {"provider", 1},
        {"address", "https://api.openai.com/v1"}, {"model", "backup-model"}});
    old.setValue("vision/activeProfile", legacy.id);
    old.sync();
    {
        VisionClient migrated(nullptr, path);
        QVERIFY2(migrated.configError().isEmpty(), qPrintable(migrated.configError()));
        QCOMPARE(migrated.profiles().size(), 2);
        QCOMPARE(migrated.activeProfileId(), legacy.id);
        QVERIFY(migrated.configured());
        migrated.detectAllowed(sample(), {"car"});
        QTRY_COMPARE(server.requests().size(), 1);
        QCOMPARE(server.requests().front().model, QStringLiteral("migrated-model"));
        QCOMPARE(server.requests().front().authorization, "Bearer old-test-key");
        server.reply(0, {});
    }
    QVERIFY(contents(path).contains(encrypted.toBase64()));
    QCOMPARE(old.value("vision/activeProfile").toString(), legacy.id);
    old.setValue("vision/activeProfile", "backup");
    old.sync();
    const VisionClient reopened(nullptr, path);
    QCOMPARE(reopened.activeProfileId(), legacy.id);
    QVERIFY(reopened.configured());
    old.clear();
    old.sync();
}

void FolderCheck::aiConfigErrors()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto previous = QDir::currentPath();
    QVERIFY(QDir::setCurrent(dir.path()));
    const auto actual = VisionProfiles::defaultPath();
    QVERIFY(QDir::setCurrent(previous));
    QCOMPARE(actual, QDir(QCoreApplication::applicationDirPath()).filePath("aida-config.json"));

    const auto path = dir.filePath("broken.json");
    const QByteArray broken("{\n  \"profiles\": [}");
    QVERIFY(put(path, broken));
    const VisionProfile profile{{}, "Fixture", {VisionProvider::Compatible, "http://localhost:1234/v1", "fixture"}};
    VisionClient damaged(nullptr, path);
    QVERIFY(damaged.configError().contains(QDir::toNativeSeparators(path)));
    QVERIFY(damaged.profiles().isEmpty());
    QVERIFY(damaged.saveProfile(profile, "test-key").contains(QDir::toNativeSeparators(path)));
    QCOMPARE(contents(path), broken);

    const auto unwritable = path + "/aida-config.json";
    VisionClient blocked(nullptr, unwritable);
    QVERIFY(blocked.configError().contains(QDir::toNativeSeparators(unwritable)));
    QVERIFY(!blocked.saveProfile(profile, "test-key").isEmpty());
    QCOMPARE(contents(path), broken);

    const auto validPath = dir.filePath("aida-config.json");
    VisionClient client(nullptr, validPath);
    QCOMPARE(client.saveProfile(profile, "test-key"), QString{});
    const auto id = client.profiles().front().id;
    const auto validBytes = contents(validPath);
    QLockFile lock(validPath + ".lock");
    QVERIFY(lock.tryLock(0));
    QVERIFY(!client.activateProfile(id).isEmpty());
    QVERIFY(client.activeProfileId().isEmpty());
    QCOMPARE(contents(validPath), validBytes);
    lock.unlock();
    QCOMPARE(client.activateProfile(id), QString{});
    QVERIFY(client.configured());

    auto edit = contents(validPath);
    edit.replace("localhost:1234", "localhost:4321");
    QVERIFY(put(validPath, edit));
    QVERIFY(!client.removeProfile(id).isEmpty());
    QCOMPARE(contents(validPath), edit);
    VisionClient mismatched(nullptr, validPath);
    QCOMPARE(mismatched.activeProfileId(), id);
    QVERIFY(!mismatched.configured());
}

void FolderCheck::aiConfigPrefetch()
{
    using namespace Driver;
    QTemporaryDir dir;
    const auto photos = dir.filePath("photos");
    const auto output = dir.filePath("output");
    QVERIFY(dir.isValid() && fixture(photos, {1, 2, 10, 21}) && QDir().mkpath(output));
    MockVision first;
    MockVision second;
    QVERIFY(setup(first) && second.listen());
    Window window(configPath_);
    window.show();
    QVERIFY(openTask(window, true, photos, output, QStringLiteral("YOLO"), QStringLiteral("person\ncar")));
    auto *list = window.findChild<QListWidget *>("annotations");
    QTRY_COMPARE(first.images(), (QList<int>{1}));
    first.reply(0, {box("person")});
    QTRY_COMPARE(first.images(), (QList<int>{1, 2}));
    window.findChild<QPushButton *>("approveAll")->click();
    QCOMPARE(list->count(), 1);
    QVERIFY(list->item(0)->text().contains(QStringLiteral("已确认")));

    bool added = false;
    bool modelSet = false;
    bool enabled = false;
    auto *config = window.findChild<QPushButton *>("visionSettings");
    QCOMPARE(config->text(), QStringLiteral("AI 配置"));
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *add = dialog->findChild<QPushButton *>("aiProfileNew");
        if (add && dialog->findChild<QLabel *>("aiProfileActive") && !dialog->findChild<QLineEdit *>()) {
            QTimer::singleShot(0, dialog, [&] {
                auto *editor = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!editor || editor == dialog)
                    return;
                auto *provider = editor->findChild<QComboBox *>("visionProvider");
                auto *name = editor->findChild<QLineEdit *>("visionProfileName");
                auto *url = editor->findChild<QLineEdit *>("visionAddress");
                auto *model = editor->findChild<QLineEdit *>("visionModel");
                auto *key = editor->findChild<QLineEdit *>("visionKey");
                auto *actions = editor->findChild<QDialogButtonBox *>();
                if (provider && name && url && model && model->isVisible()
                    && key && actions && key->echoMode() == QLineEdit::Password) {
                    provider->setCurrentIndex(provider->findData(static_cast<int>(VisionProvider::Compatible)));
                    name->setText(QStringLiteral("自建 Qwen"));
                    url->setText(second.url());
                    key->setText("second-test-key");
                    actions->button(QDialogButtonBox::Save)->click();
                    added = editor->result() == QDialog::Accepted;
                }
                if (!added)
                    editor->reject();
            });
            add->click();
            auto *setModel = dialog->findChild<QPushButton *>("aiProfileSetModel");
            if (added && setModel && !dialog->findChild<QPushButton *>("aiProfileEnable")) {
                QTimer::singleShot(0, dialog, [&] {
                    auto *editor = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                    if (!editor || editor == dialog)
                        return;
                    auto *model = editor->findChild<QLineEdit *>("visionModel");
                    auto *key = editor->findChild<QLineEdit *>("visionKey");
                    auto *actions = editor->findChild<QDialogButtonBox *>();
                    if (model && model->text().isEmpty() && key && key->text().isEmpty() && actions) {
                        model->setText("second-model");
                        actions->button(QDialogButtonBox::Save)->click();
                        modelSet = editor->result() == QDialog::Accepted;
                    }
                    if (!modelSet)
                        editor->reject();
                });
                setModel->click();
            }
            auto *enable = dialog->findChild<QPushButton *>("aiProfileEnable");
            auto *active = dialog->findChild<QLabel *>("aiProfileActive");
            if (added && active && active->parentWidget()->findChild<QLabel *>("aiProfileName")->text() == "Folder fixture"
                && enable && second.requests().isEmpty()) {
                enable->click();
                active = dialog->findChild<QLabel *>("aiProfileActive");
                enabled = active && active->parentWidget()->findChild<QLabel *>("aiProfileName")->text()
                    == QStringLiteral("自建 Qwen");
            }
        }
        dialog->reject();
    });
    config->click();
    QVERIFY(added && modelSet && enabled);
    QTRY_COMPARE(second.images(), (QList<int>{2}));
    QCOMPARE(second.requests().front().model, QStringLiteral("second-model"));
    QCOMPARE(second.requests().front().authorization, "Bearer second-test-key");
    first.reply(1, {box("person")});
    second.reply(0, {box("car")});
    QCOMPARE(list->count(), 1);
    QVERIFY(list->item(0)->text().contains(QStringLiteral("person  ·  已确认")));
    window.findChild<QPushButton *>("saveImage")->click();
    QTRY_COMPARE(list->count(), 1);
    QTRY_VERIFY(list->item(0) && list->item(0)->text().contains(QStringLiteral("car  ·  待审核")));
    QCOMPARE(first.images(), (QList<int>{1, 2}));
    QTRY_COMPARE(second.images(), (QList<int>{2, 10}));
    second.reply(1, {});
}
