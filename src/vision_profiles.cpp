#include "vision_profiles.h"

#include "protocol.h"

#include <QRegularExpression>
#include <QSettings>
#include <QUuid>
#include <QVariantMap>

#include <algorithm>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dpapi.h>
#endif

namespace {
QString profilePath(const QString &id)
{
    return QStringLiteral("vision/profiles/") + id;
}

#ifdef Q_OS_WIN
QByteArray protectKey(const VisionProfile &profile, const QByteArray &bytes, bool encrypt)
{
    if (bytes.isEmpty())
        return {};
    const QByteArray binding = QByteArray::number(static_cast<int>(profile.config.provider)) + '\n'
        + profile.id.toUtf8() + '\n' + profile.config.address.toUtf8();
    DATA_BLOB input{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE *>(const_cast<char *>(bytes.constData()))};
    DATA_BLOB entropy{static_cast<DWORD>(binding.size()), reinterpret_cast<BYTE *>(const_cast<char *>(binding.constData()))};
    DATA_BLOB output{};
    const bool ok = encrypt
        ? CryptProtectData(&input, L"AIDA API Key", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)
        : CryptUnprotectData(&input, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output);
    if (!ok)
        return {};
    const QByteArray result(reinterpret_cast<const char *>(output.pbData), output.cbData);
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return result;
}
#endif
}

VisionProfile VisionProfiles::read(const QString &id)
{
    if (id.isEmpty())
        return {{}, {}, {VisionProvider::DashScope, {}, {}}};
    const auto data = QSettings().value(profilePath(id)).toMap();
    const int provider = data.value(QStringLiteral("provider"), -1).toInt();
    if (provider < 0 || provider > static_cast<int>(VisionProvider::Compatible))
        return {{}, {}, {VisionProvider::DashScope, {}, {}}};
    return {id, data.value(QStringLiteral("name")).toString(),
            {static_cast<VisionProvider>(provider), data.value(QStringLiteral("address")).toString(),
             data.value(QStringLiteral("model")).toString()}};
}

QVector<VisionProfile> VisionClient::profiles()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("vision/profiles"));
    QVector<VisionProfile> result;
    for (const QString &id : settings.childKeys()) {
        const auto profile = VisionProfiles::read(id);
        if (!profile.id.isEmpty())
            result.append(profile);
    }
    std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return result;
}

QByteArray VisionProfiles::readKey(const VisionProfile &profile)
{
#ifdef Q_OS_WIN
    const auto stored = QSettings().value(profilePath(profile.id)).toMap();
    return protectKey(profile, stored.value(QStringLiteral("key")).toByteArray(), false);
#else
    Q_UNUSED(profile);
    return {};
#endif
}

bool VisionProfiles::write(const VisionProfile &profile, const QByteArray &key)
{
    QVariantMap entry{{QStringLiteral("name"), profile.name},
                      {QStringLiteral("provider"), static_cast<int>(profile.config.provider)},
                      {QStringLiteral("address"), profile.config.address},
                      {QStringLiteral("model"), profile.config.model}};
#ifdef Q_OS_WIN
    const QByteArray encrypted = protectKey(profile, key, true);
    if (encrypted.isEmpty())
        return false;
    entry.insert(QStringLiteral("key"), encrypted);
#else
    Q_UNUSED(key);
#endif
    QSettings settings;
    settings.setValue(profilePath(profile.id), entry);
    settings.setValue(QStringLiteral("vision/activeProfile"), profile.id);
    settings.sync();
    return settings.status() == QSettings::NoError;
}

namespace {
int providerIndex(VisionProvider provider) { return static_cast<int>(provider); }

QString settingsPrefix(VisionProvider provider)
{
    return QStringLiteral("vision/provider-%1/").arg(providerIndex(provider));
}

QString dashScopeAddress(const QString &workspace)
{
    static const QRegularExpression validWorkspace(QStringLiteral("^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$"));
    return validWorkspace.match(workspace).hasMatch()
        ? QStringLiteral("https://%1.cn-beijing.maas.aliyuncs.com/compatible-mode/v1").arg(workspace)
        : QString{};
}

QString defaultAddress(VisionProvider provider)
{
    switch (provider) {
    case VisionProvider::DashScope:
        return dashScopeAddress(qEnvironmentVariable("DASHSCOPE_WORKSPACE_ID").trimmed());
    case VisionProvider::OpenAI:
        return QStringLiteral("https://api.openai.com/v1");
    case VisionProvider::Gemini:
        return QStringLiteral("https://generativelanguage.googleapis.com/v1beta");
    case VisionProvider::Compatible:
        return {};
    }
    return {};
}

QByteArray environmentKey(const VisionConfig &config)
{
    const QUrl target = Protocol::url(config);
    const auto builtIn = Protocol::url({config.provider, defaultAddress(config.provider), config.model});
    // Environment keys belong to the official endpoint, including after editing a provider preset.
    if (target.isEmpty() || target != builtIn)
        return {};
    switch (config.provider) {
    case VisionProvider::DashScope:
        return qgetenv("DASHSCOPE_API_KEY").trimmed();
    case VisionProvider::OpenAI:
        return qgetenv("OPENAI_API_KEY").trimmed();
    case VisionProvider::Gemini:
        return qgetenv("GEMINI_API_KEY").trimmed();
    case VisionProvider::Compatible:
        break;
    }
    return {};
}

bool validKey(const QString &key)
{
    static const QRegularExpression printable(QStringLiteral("^[!-~]+$"));
    return printable.match(key).hasMatch();
}

}

QString providerName(VisionProvider provider)
{
    switch (provider) {
    case VisionProvider::DashScope: return QStringLiteral("阿里云百炼");
    case VisionProvider::OpenAI: return QStringLiteral("OpenAI");
    case VisionProvider::Gemini: return QStringLiteral("Google Gemini");
    case VisionProvider::Compatible: return QStringLiteral("自定义（OpenAI 兼容）");
    }
    return {};
}

VisionConfig VisionClient::savedConfig(VisionProvider provider)
{
    VisionConfig config{provider, defaultAddress(provider), {}};
    switch (provider) {
    case VisionProvider::DashScope:
        config.model = QStringLiteral("qwen3-vl-plus");
        break;
    case VisionProvider::OpenAI:
        config.model = QStringLiteral("gpt-4.1-mini");
        break;
    case VisionProvider::Gemini:
        config.model = QStringLiteral("gemini-3.6-flash");
        break;
    case VisionProvider::Compatible:
        break;
    }
    const QSettings settings;
    const auto prefix = settingsPrefix(provider);
    const QString address = settings.value(prefix + QStringLiteral("address")).toString().trimmed();
    if (!address.isEmpty()) {
        const QString oldWorkspace = provider == VisionProvider::DashScope ? dashScopeAddress(address) : QString{};
        config.address = oldWorkspace.isEmpty() ? address : oldWorkspace;
    }
    config.model = settings.value(prefix + QStringLiteral("model"), config.model).toString();
    return config;
}

VisionClient::VisionClient(QObject *parent)
    : QObject(parent)
{
    const QSettings settings;
    const auto active = VisionProfiles::read(settings.value(QStringLiteral("vision/activeProfile")).toString());
    if (!active.id.isEmpty()) {
        profileId_ = active.id;
        config_ = active.config;
        apiKey_ = VisionProfiles::readKey(active);
    } else {
        const int saved = settings.value(QStringLiteral("vision/selectedProvider")).toInt();
        config_ = savedConfig(static_cast<VisionProvider>(qBound(0, saved, providerIndex(VisionProvider::Compatible))));
    }
    if (apiKey_.isEmpty()) {
        const auto key = environmentKey(config_);
        if (validKey(QString::fromLatin1(key)))
            apiKey_ = key;
    }
}

bool VisionClient::configured() const
{
    return !config_.model.isEmpty() && !Protocol::url(config_).isEmpty() && !apiKey_.isEmpty();
}

QString VisionClient::saveProfile(VisionProfile profile, const QString &apiKey)
{
    auto &config = profile.config;
    config.address = config.address.trimmed();
    config.model = config.model.trimmed();
    if (config.model.isEmpty())
        return QStringLiteral("请填写模型 ID。");
    if (Protocol::url(config).isEmpty())
        return QStringLiteral("URL 或模型 ID 无效。");

    const auto previous = VisionProfiles::read(profile.id);
    if (!profile.id.isEmpty() && previous.id.isEmpty())
        return QStringLiteral("找不到这套配置。");

    QString key = apiKey.trimmed();
    if (key.isEmpty()) {
        if (!previous.id.isEmpty() && previous.config.provider == config.provider
            && previous.config.address == config.address) {
            const auto stored = sessionKeys_.value(profile.id);
            key = QString::fromLatin1(stored.isEmpty() ? VisionProfiles::readKey(previous) : stored);
        }
        if (key.isEmpty())
            key = QString::fromLatin1(environmentKey(config));
    }
    if (!validKey(key))
        return QStringLiteral("请填写有效的 API Key。");

    if (profile.id.isEmpty())
        profile.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    profile.name = profile.name.simplified();
    if (profile.name.isEmpty())
        profile.name = config.model;

    const auto bytes = key.toLatin1();
    if (!VisionProfiles::write(profile, bytes))
        return QStringLiteral("无法保存 API 配置。");
    profileId_ = profile.id;
    config_ = config;
    apiKey_ = bytes;
    sessionKeys_.insert(profileId_, bytes);
    return {};
}
