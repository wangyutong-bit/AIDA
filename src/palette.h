#pragma once

#include <QColor>
#include <QHash>
#include <QString>

class Palette {
public:
    QColor color(const QString &label);

private:
    QHash<QString, QColor> colors_;
};
