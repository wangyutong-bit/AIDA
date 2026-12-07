#include "vision.h"

#include "protocol.h"

VisionClient::VisionClient(QObject *parent, const QString &configPath)
    : QObject(parent), profiles_(configPath)
{
    loadActive();
}

bool VisionClient::configured() const
{
    return !config_.model.isEmpty() && !Protocol::url(config_).isEmpty() && !apiKey_.isEmpty();
}

bool VisionClient::hasKey(const QString &id) const
{
    const auto *entry = profiles_.find(id);
    return entry && !profiles_.key(*entry).isEmpty();
}

QString VisionClient::saveProfile(VisionProfile profile, const QString &apiKey)
{
    const auto error = profiles_.save(profile, apiKey);
    if (error.isEmpty())
        loadActive();
    return error;
}

QString VisionClient::activateProfile(const QString &id)
{
    const auto previous = activeProfileId();
    const auto error = profiles_.activate(id);
    if (error.isEmpty())
        loadActive(previous != activeProfileId());
    return error;
}

QString VisionClient::removeProfile(const QString &id)
{
    const auto previous = activeProfileId();
    const auto error = profiles_.remove(id);
    if (error.isEmpty())
        loadActive(previous != activeProfileId());
    return error;
}

void VisionClient::loadActive(bool selectionChanged)
{
    const auto *entry = profiles_.find(activeProfileId());
    const auto config = entry ? entry->profile.config : VisionConfig{};
    const auto key = entry ? profiles_.key(*entry) : QByteArray{};
    if (!selectionChanged && config.provider == config_.provider && config.address == config_.address
        && config.model == config_.model && config.api() == config_.api() && key == apiKey_)
        return;
    cancel();
    config_ = config;
    apiKey_ = key;
    emit profileChanged();
}
