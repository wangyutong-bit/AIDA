#include "vision_profiles.h"

#include "language.h"

#include "protocol.h"
#include "vision_legacy.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

namespace {
const QStringList providers{QStringLiteral("dashscope"), QStringLiteral("openai"),
                            QStringLiteral("gemini"), QStringLiteral("compatible"),
                            QStringLiteral("anthropic"), QStringLiteral("openrouter"), QStringLiteral("siliconflow")};
const auto openAiFormat = QStringLiteral("openai");
const auto anthropicFormat = QStringLiteral("anthropic");
}

bool VisionConfig::sameEndpoint(const VisionConfig &other) const
{
    return provider == other.provider && address == other.address && api() == other.api();
}

VisionApi VisionConfig::api() const
{
    switch (provider) {
    case VisionProvider::Compatible: return customApi;
    case VisionProvider::Anthropic: return VisionApi::AnthropicMessages;
    case VisionProvider::Gemini: return VisionApi::Gemini;
    default: return VisionApi::OpenAIChat;
    }
}

QString apiName(VisionApi api)
{
    switch (api) {
    case VisionApi::OpenAIChat: return QStringLiteral("OpenAI Chat Completions");
    case VisionApi::AnthropicMessages: return QStringLiteral("Anthropic Messages");
    case VisionApi::Gemini: return QStringLiteral("Gemini generateContent");
    }
    return {};
}

QString VisionProfiles::defaultPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("aida-config.json"));
}

VisionProfiles::VisionProfiles(const QString &path)
    : path_(path.isEmpty() ? defaultPath() : QFileInfo(path).absoluteFilePath())
{
    const QFileInfo info(path_);
    existing_ = info.exists() || info.isSymLink();
    if (!existing_) {
        profiles_ = legacyProfiles(active_);
        error_ = write(profiles_, active_);
        return;
    }

    QFile file(path_);
    const bool opened = file.open(QIODevice::ReadOnly);
    if (opened)
        disk_ = file.readAll();
    if (!opened || file.error() != QFileDevice::NoError) {
        error_ = fileError(file.errorString());
        readable_ = false;
        return;
    }
    readable_ = read(disk_);
}

bool VisionProfiles::read(const QByteArray &data)
{
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(data, &parse);
    const auto root = doc.object();
    const auto array = root.value(QStringLiteral("profiles"));
    const auto active = root.value(QStringLiteral("activeProfileId"));
    if (parse.error != QJsonParseError::NoError) {
        error_ = fileError(L::tr("Could not read JSON at byte %1. %2").arg(parse.offset).arg(parse.errorString()));
        return false;
    }

    error_ = fileError(L::tr("Invalid configuration fields. Check profiles and activeProfileId."));
    if (!array.isArray() || !active.isString())
        return false;
    QSet<QString> ids;
    QVector<StoredProfile> entries;
    for (const auto &value : array.toArray()) {
        const auto item = value.toObject();
        const auto id = item.value(QStringLiteral("id")).toString();
        const auto name = item.value(QStringLiteral("name")).toString();
        const auto url = item.value(QStringLiteral("url"));
        const auto model = item.value(QStringLiteral("modelId"));
        const auto secret = item.value(QStringLiteral("keyDpapi"));
        const auto providerIndex = providers.indexOf(item.value(QStringLiteral("provider")).toString());
        if (id.trimmed().isEmpty() || ids.contains(id) || name.trimmed().isEmpty() || providerIndex < 0
            || !url.isString() || !model.isString() || (!secret.isUndefined() && !secret.isString()))
            return false;
        const auto key = QByteArray::fromBase64Encoding(secret.toString().toLatin1(),
                                                      QByteArray::AbortOnBase64DecodingErrors);
        if (!key)
            return false;
        const auto provider = static_cast<VisionProvider>(providerIndex);
        VisionConfig config{provider, url.toString(), model.toString()};
        const auto format = item.value(QStringLiteral("apiFormat"));
        if (provider == VisionProvider::Compatible && !format.isUndefined()) {
            if (format.toString() == anthropicFormat)
                config.customApi = VisionApi::AnthropicMessages;
            else if (format.toString() != openAiFormat)
                return false;
        }
        ids.insert(id);
        entries.append({{id, name, config}, key.decoded, {}});
    }
    if (!active.toString().isEmpty() && !ids.contains(active.toString()))
        return false;
    active_ = active.toString();
    profiles_ = entries;
    root_ = root;
    error_.clear();
    return true;
}

QString VisionProfiles::fileError(const QString &message) const
{
    return QStringLiteral("%1\n%2").arg(QDir::toNativeSeparators(path_), message);
}

QString VisionProfiles::write(const QVector<StoredProfile> &profiles, const QString &active)
{
    QJsonArray array;
    for (const auto &entry : profiles) {
        const auto &profile = entry.profile;
        QJsonObject item{{QStringLiteral("id"), profile.id}, {QStringLiteral("name"), profile.name},
                         {QStringLiteral("provider"), providers.at(static_cast<int>(profile.config.provider))},
                         {QStringLiteral("url"), profile.config.address}, {QStringLiteral("modelId"), profile.config.model}};
        if (profile.config.provider == VisionProvider::Compatible)
            item.insert(QStringLiteral("apiFormat"), profile.config.api() == VisionApi::AnthropicMessages
                ? anthropicFormat : openAiFormat);
        if (!entry.encryptedKey.isEmpty())
            item.insert(QStringLiteral("keyDpapi"), QString::fromLatin1(entry.encryptedKey.toBase64()));
        array.append(item);
    }
    auto root = root_;
    root.insert(QStringLiteral("activeProfileId"), active);
    root.insert(QStringLiteral("profiles"), array);
    if (root_.isEmpty())
        root_ = root;
    const auto error = write(root);
    if (error.isEmpty()) {
        profiles_ = profiles;
        active_ = active;
    }
    return error;
}

QString VisionProfiles::language() const
{
    return root_.value(QStringLiteral("language")).toString() == QStringLiteral("zh_CN")
        ? QStringLiteral("zh_CN") : QStringLiteral("en");
}

bool VisionProfiles::welcomeShown() const
{
    return root_.value(QStringLiteral("welcomeShown")).toBool();
}

QString VisionProfiles::saveUi(const QString &language, bool welcomeShown)
{
    auto root = root_;
    root.insert(QStringLiteral("language"), language);
    root.insert(QStringLiteral("welcomeShown"), welcomeShown);
    return write(root);
}

QString VisionProfiles::write(const QJsonObject &root)
{
    if (!readable_)
        return error_;
    const QFileInfo info(path_);
    if (!info.dir().exists())
        return fileError(L::tr("The configuration directory does not exist or cannot be accessed."));
    QLockFile lock(path_ + QStringLiteral(".lock"));
    if (!lock.tryLock(0)) {
        return fileError(lock.error() == QLockFile::LockFailedError
            ? L::tr("Another AIDA instance is writing the configuration. Try again in a moment.")
            : L::tr("Could not write to the configuration directory. Check its path and permissions."));
    }

    if ((info.exists() || info.isSymLink()) != existing_)
        return fileError(L::tr("The configuration file has changed. Restart AIDA before saving again."));
    if (existing_) {
        QFile old(path_);
        if (!old.open(QIODevice::ReadOnly))
            return fileError(old.errorString());
        const auto contents = old.readAll();
        if (old.error() != QFileDevice::NoError)
            return fileError(old.errorString());
        if (contents != disk_)
            return fileError(L::tr("The configuration file has changed. Restart AIDA before saving again."));
    }

    const auto data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return fileError(file.errorString());

    disk_ = data;
    existing_ = true;
    root_ = root;
    error_.clear();
    return {};
}

const StoredProfile *VisionProfiles::find(const QString &id) const
{
    for (const auto &entry : profiles_) {
        if (entry.profile.id == id)
            return &entry;
    }
    return nullptr;
}

QVector<VisionProfile> VisionProfiles::list() const
{
    QVector<VisionProfile> result;
    result.reserve(profiles_.size());
    for (const auto &entry : profiles_)
        result.append(entry.profile);
    return result;
}

QByteArray VisionProfiles::key(const StoredProfile &entry) const
{
    if (!entry.sessionKey.isEmpty())
        return entry.sessionKey;
    const auto key = entry.encryptedKey.isEmpty() ? VisionKeys::environment(entry.profile.config)
                                                : VisionKeys::open(entry.profile, entry.encryptedKey);
    return VisionKeys::valid(key) ? key : QByteArray{};
}

QString VisionProfiles::save(VisionProfile profile, const QString &password)
{
    if (!readable_)
        return error_;
    profile.name = profile.name.trimmed();
    profile.config.address = profile.config.address.trimmed();
    profile.config.model = profile.config.model.trimmed();
    if (profile.name.isEmpty())
        return L::tr("Enter a profile name.");
    const bool mayOmitModel = profile.config.provider == VisionProvider::Compatible
        && (profile.id.isEmpty() || profile.id != active_);
    if (profile.config.model.isEmpty() && !mayOmitModel)
        return L::tr("Enter a model ID.");
    const auto provider = static_cast<int>(profile.config.provider);
    if (provider < 0 || provider >= providers.size() || Protocol::url(profile.config).isEmpty()
        || (profile.config.provider == VisionProvider::Compatible && profile.config.api() != VisionApi::OpenAIChat
            && profile.config.api() != VisionApi::AnthropicMessages))
        return L::tr("Enter a valid endpoint URL and model ID.");

    const StoredProfile *previous = find(profile.id);
    if (!profile.id.isEmpty() && !previous)
        return L::tr("Could not find this profile.");
    const bool sameEndpoint = previous && previous->profile.config.sameEndpoint(profile.config);
    if (profile.id.isEmpty())
        profile.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    StoredProfile entry{profile, {}, {}};
    const auto input = password.trimmed();
    if (input.isEmpty()) {
        if (!sameEndpoint || key(*previous).isEmpty())
            return L::tr("Enter an API key for this endpoint.");
        entry.encryptedKey = previous->encryptedKey;
        entry.sessionKey = previous->sessionKey;
    } else {
        const auto key = input.toLatin1();
        if (QString::fromLatin1(key) != input || !VisionKeys::valid(key))
            return L::tr("The API key contains invalid characters.");
#ifdef Q_OS_WIN
        entry.encryptedKey = VisionKeys::seal(profile, key);
        if (entry.encryptedKey.isEmpty())
            return fileError(L::tr("Windows could not encrypt the API key."));
#else
        entry.sessionKey = key;
#endif
    }

    auto profiles = profiles_;
    if (previous)
        profiles[previous - profiles_.constData()] = entry;
    else
        profiles.append(entry);
    return write(profiles, active_);
}

QString VisionProfiles::activate(const QString &id)
{
    if (!readable_)
        return error_;
    const auto *entry = find(id);
    if (!entry)
        return L::tr("Could not find this profile.");
    if (entry->profile.config.model.isEmpty() || Protocol::url(entry->profile.config).isEmpty())
        return L::tr("Edit the endpoint URL and model ID for this profile first.");
    if (key(*entry).isEmpty())
        return L::tr("Enter an API key for this profile first.");
    return active_ == id ? QString{} : write(profiles_, id);
}

QString VisionProfiles::remove(const QString &id)
{
    if (!readable_)
        return error_;
    const auto *entry = find(id);
    if (!entry)
        return L::tr("Could not find this profile.");
    auto profiles = profiles_;
    profiles.removeAt(entry - profiles_.constData());
    return write(profiles, active_ == id ? QString{} : active_);
}
