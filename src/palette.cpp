#include "palette.h"

#include <array>

QColor Palette::color(const QString &label)
{
    if (label.isEmpty())
        return QColor("#947ba8");

    const QString key = label.toCaseFolded();
    const auto existing = colors_.constFind(key);
    if (existing != colors_.cend())
        return existing.value();

    static const std::array palette{
        QColor("#2b6fd7"), QColor("#db781d"), QColor("#15825c"), QColor("#b73d89"),
        QColor("#8351ca"), QColor("#a87c04"), QColor("#16889e"), QColor("#d04a56"),
        QColor("#6d8324"), QColor("#935e44"), QColor("#386ca0"), QColor("#a14bd7"),
        QColor("#13827b"), QColor("#cb607f"), QColor("#60794c"), QColor("#6954e2")
    };
    const auto index = colors_.size();
    const QColor next = index < qsizetype(palette.size()) ? palette[size_t(index)]
        : QColor::fromHsl(int(index * 137 % 360), 155, 142);
    colors_.insert(key, next);
    return next;
}
