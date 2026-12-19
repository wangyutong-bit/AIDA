#pragma once

#include <QRectF>
#include <QPolygonF>
#include <QRegularExpression>
#include <QString>

struct Annotation {
    QRectF bounds; // Pixel coordinates in the decoded image.
    QString label;
    bool approved = false;
    QList<QPolygonF> contour;
    bool contourApproved = false;
};

inline bool sameCategory(const QString &a, const QString &b)
{
    return a.compare(b, Qt::CaseInsensitive) == 0;
}

inline bool inCategory(const QString &label, const QString &category)
{
    return category.isEmpty() || sameCategory(label, category);
}

inline bool isEnglishCategory(const QString &label)
{
    static const QRegularExpression english(QStringLiteral("^(?=.*[A-Za-z])[A-Za-z0-9][A-Za-z0-9 _.'/-]{0,79}$"));
    return english.match(label).hasMatch();
}

