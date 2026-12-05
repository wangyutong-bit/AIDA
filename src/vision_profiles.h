#pragma once

#include "vision.h"

namespace VisionProfiles {
VisionProfile read(const QString &id);
QByteArray readKey(const VisionProfile &profile);
bool write(const VisionProfile &profile, const QByteArray &key);
}
