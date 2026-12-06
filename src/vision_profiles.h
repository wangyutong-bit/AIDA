#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

enum class VisionProvider { DashScope, OpenAI, Gemini, Compatible };

struct VisionConfig {
    VisionProvider provider = VisionProvider::DashScope;
    QString address;
    QString model;
};

struct VisionProfile {
    QString id;
    QString name;
    VisionConfig config;
};

QString providerName(VisionProvider provider);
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
    const StoredProfile *find(const QString &id) const;
    QVector<VisionProfile> list() const;
    QByteArray key(const StoredProfile &entry) const;
    QString save(VisionProfile profile, const QString &password);
    QString activate(const QString &id);
    QString remove(const QString &id);

private:
    bool read(const QByteArray &data);
    QString write(const QVector<StoredProfile> &profiles, const QString &active);
    QString fileError(const QString &message) const;

    QString path_;
    QString error_;
    QByteArray disk_;
    QVector<StoredProfile> profiles_;
    QString active_;
    bool existing_ = false;
    bool readable_ = true;
};
