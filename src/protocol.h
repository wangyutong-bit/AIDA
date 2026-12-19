#pragma once

#include "annotation.h"
#include "vision_profiles.h"

#include <optional>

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
    static bool knownTextOnly(const VisionConfig &config);
    static QString imagePrompt(VisionProvider provider, const QString &instruction, bool restricted);
    static std::optional<QVector<Annotation>> detections(const QJsonArray &items, const QSize &size,
                                                         VisionProvider provider, const QStringList &classes);
    static QJsonObject body(const VisionConfig &config, const QString &prompt, const QByteArray &jpeg, bool suggestions);
    static Reply reply(const QJsonObject &response, VisionApi api);
    static QJsonValue items(QString text, bool suggestions);
    static QString label(const QJsonValue &value);
    static QString english(const QString &label);
    static Annotation box(const QJsonValue &value, const QSize &imageSize, bool preferYFirst = false);
};
