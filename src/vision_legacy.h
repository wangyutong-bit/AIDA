#pragma once

#include "vision_profiles.h"

namespace VisionKeys {
QByteArray seal(const VisionProfile &profile, const QByteArray &key);
QByteArray open(const VisionProfile &profile, const QByteArray &key);
QByteArray environment(const VisionConfig &config);
bool valid(const QByteArray &key);
}

QVector<StoredProfile> legacyProfiles(QString &active);
