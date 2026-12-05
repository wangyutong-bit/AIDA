#pragma once

#include <QRectF>
#include <QString>

struct Annotation {
    QRectF bounds; // Pixel coordinates in the decoded image.
    QString label;
    bool approved = false;
};

