#include "vision_legacy.h"

#include "language.h"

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
#ifdef Q_OS_WIN
QByteArray protectKey(const VisionProfile &profile, const QByteArray &bytes, bool encrypt)
{
    if (bytes.isEmpty())
        return {};
    QByteArray binding = QByteArray::number(static_cast<int>(profile.config.provider)) + '\n'
        + profile.id.toUtf8() + '\n' + profile.config.address.toUtf8();
    // Keep existing OpenAI-compatible profiles readable with their original binding.
    if (profile.config.provider == VisionProvider::Compatible && profile.config.api() == VisionApi::AnthropicMessages)
        binding += "\nanthropic";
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
    case VisionProvider::Anthropic:
        return QStringLiteral("https://api.anthropic.com/v1");
    case VisionProvider::OpenRouter:
        return QStringLiteral("https://openrouter.ai/api/v1");
    case VisionProvider::SiliconFlow:
        return QStringLiteral("https://api.siliconflow.cn/v1");
    case VisionProvider::Compatible:
        return {};
    }
    return {};
}

}

QString providerName(VisionProvider provider)
{
    switch (provider) {
    case VisionProvider::DashScope: return L::tr("Alibaba Cloud Bailian");
    case VisionProvider::OpenAI: return QStringLiteral("OpenAI");
    case VisionProvider::Gemini: return QStringLiteral("Google Gemini");
    case VisionProvider::Compatible: return L::tr("Custom");
    case VisionProvider::Anthropic: return QStringLiteral("Anthropic");
    case VisionProvider::OpenRouter: return QStringLiteral("OpenRouter");
    case VisionProvider::SiliconFlow: return L::tr("SiliconFlow");
    }
    return {};
}

VisionConfig providerDefaults(VisionProvider provider)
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
    case VisionProvider::Anthropic:
        config.model = QStringLiteral("claude-haiku-4-5-20251001");
        break;
    case VisionProvider::OpenRouter:
        config.model = QStringLiteral("qwen/qwen3-vl-32b-instruct");
        break;
    case VisionProvider::SiliconFlow:
        config.model = QStringLiteral("Qwen/Qwen3-VL-32B-Instruct");
        break;
    case VisionProvider::Compatible:
        break;
    }
    return config;
}

QByteArray VisionKeys::seal(const VisionProfile &profile, const QByteArray &key)
{
#ifdef Q_OS_WIN
    return protectKey(profile, key, true);
#else
    Q_UNUSED(profile);
    Q_UNUSED(key);
    return {};
#endif
}

QByteArray VisionKeys::open(const VisionProfile &profile, const QByteArray &key)
{
#ifdef Q_OS_WIN
    return protectKey(profile, key, false);
#else
    Q_UNUSED(profile);
    Q_UNUSED(key);
    return {};
#endif
}

QByteArray VisionKeys::environment(const VisionConfig &config)
{
    const QUrl target = Protocol::url(config);
    const auto builtIn = Protocol::url({config.provider, defaultAddress(config.provider), config.model});
    if (target.isEmpty() || target != builtIn)
        return {};
    switch (config.provider) {
    case VisionProvider::DashScope: return qgetenv("DASHSCOPE_API_KEY").trimmed();
    case VisionProvider::OpenAI: return qgetenv("OPENAI_API_KEY").trimmed();
    case VisionProvider::Gemini: return qgetenv("GEMINI_API_KEY").trimmed();
    case VisionProvider::Anthropic: return qgetenv("ANTHROPIC_API_KEY").trimmed();
    case VisionProvider::OpenRouter: return qgetenv("OPENROUTER_API_KEY").trimmed();
    case VisionProvider::SiliconFlow: return qgetenv("SILICONFLOW_API_KEY").trimmed();
    case VisionProvider::Compatible: return {};
    }
    return {};
}

bool VisionKeys::valid(const QByteArray &key)
{
    return !key.isEmpty() && std::all_of(key.cbegin(), key.cend(), [](char c) {
        return c >= '!' && c <= '~';
    });
}

QVector<StoredProfile> legacyProfiles(QString &active)
{
    QSettings settings;
    const QString saved = settings.value(QStringLiteral("vision/activeProfile")).toString();
    settings.beginGroup(QStringLiteral("vision/profiles"));
    QVector<StoredProfile> profiles;
    for (const QString &id : settings.childKeys()) {
        const auto data = settings.value(id).toMap();
        const int provider = data.value(QStringLiteral("provider"), -1).toInt();
        if (provider < 0 || provider > providerIndex(VisionProvider::Compatible))
            continue;
        const VisionConfig config{static_cast<VisionProvider>(provider),
                                  data.value(QStringLiteral("address")).toString(),
                                  data.value(QStringLiteral("model")).toString()};
        const auto name = data.value(QStringLiteral("name")).toString();
        profiles.append(StoredProfile{{id, name.isEmpty() ? providerName(config.provider) : name, config},
                                      data.value(QStringLiteral("key")).toByteArray(), {}});
        if (id == saved)
            active = id;
    }
    settings.endGroup();
    if (!active.isEmpty())
        return profiles;

    const int index = settings.value(QStringLiteral("vision/selectedProvider")).toInt();
    const auto provider = static_cast<VisionProvider>(qBound(0, index, providerIndex(VisionProvider::Compatible)));
    auto config = providerDefaults(provider);
    const auto prefix = settingsPrefix(provider);
    const auto address = settings.value(prefix + QStringLiteral("address")).toString().trimmed();
    if (!address.isEmpty()) {
        const auto oldWorkspace = provider == VisionProvider::DashScope ? dashScopeAddress(address) : QString{};
        config.address = oldWorkspace.isEmpty() ? address : oldWorkspace;
    }
    config.model = settings.value(prefix + QStringLiteral("model"), config.model).toString();
    if (VisionKeys::valid(VisionKeys::environment(config))) {
        active = QUuid::createUuid().toString(QUuid::WithoutBraces);
        profiles.append(StoredProfile{{active, providerName(provider), config}, {}, {}});
    }
    return profiles;
}
