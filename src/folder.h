#pragma once

#include <QStringList>

namespace Folder {
QStringList images(const QString &directory);
QStringList parseClasses(const QString &text);
}
