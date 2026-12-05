#pragma once

#include "vision.h"

#include <QJsonObject>
#include <QSize>
#include <QUrl>

class Protocol {
public:
    struct Reply {
        QString text;
        bool truncated = false;
    };

    static QUrl url(const VisionConfig &config);
    static QJsonObject body(const VisionConfig &config, const QString &prompt, const QByteArray &jpeg, bool suggestions);
    static Reply reply(const QJsonObject &response, VisionProvider provider);
    static QJsonValue items(QString text, bool suggestions);
    static QString label(const QJsonValue &value);
    static QString english(const QString &label);
    static Annotation box(const QJsonValue &value, const QSize &imageSize, bool preferYFirst = false);
};
