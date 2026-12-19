#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

enum class VisionProvider { DashScope, OpenAI, Gemini, Compatible, Anthropic, OpenRouter, SiliconFlow };
enum class VisionApi { OpenAIChat, AnthropicMessages, Gemini };

struct VisionConfig {
    VisionProvider provider = VisionProvider::DashScope;
    QString address;
    QString model;
    VisionApi customApi = VisionApi::OpenAIChat;

    VisionApi api() const;
    bool sameEndpoint(const VisionConfig &other) const;
};

struct VisionProfile {
    QString id;
    QString name;
    VisionConfig config;
};

QString providerName(VisionProvider provider);
QString apiName(VisionApi api);
VisionConfig providerDefaults(VisionProvider provider);

struct StoredProfile {
    VisionProfile profile;
    QByteArray encryptedKey;
    QByteArray sessionKey;
};

class VisionProfiles {
public:
    explicit VisionProfiles(const QString &path = {});
    static QString defaultPath();
    const QString &error() const { return error_; }
    const QString &activeId() const { return active_; }
    QString language() const;
    bool welcomeShown() const;
    QString saveUi(const QString &language, bool welcomeShown);
    const StoredProfile *find(const QString &id) const;
    QVector<VisionProfile> list() const;
    QByteArray key(const StoredProfile &entry) const;
    QString save(VisionProfile profile, const QString &password);
    QString activate(const QString &id);
    QString remove(const QString &id);

private:
    bool read(const QByteArray &data);
    QString write(const QVector<StoredProfile> &profiles, const QString &active);
    QString write(const QJsonObject &root);
    QString fileError(const QString &message) const;

    QString path_;
    QString error_;
    QByteArray disk_;
    QJsonObject root_;
    QVector<StoredProfile> profiles_;
    QString active_;
    bool existing_ = false;
    bool readable_ = true;
};
