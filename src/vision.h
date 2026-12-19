#pragma once

#include "annotation.h"
#include "background_job.h"
#include "language.h"
#include "vision_profiles.h"

#include <QNetworkAccessManager>
#include <QHash>
#include <QPointer>
#include <QSize>
#include <QVector>

#include <functional>

class QImage;
class QJsonObject;
class QNetworkReply;

struct VisionInput {
    QSize size;
    QByteArray jpeg;
};

class VisionClient : public QObject {
    Q_OBJECT

public:
    explicit VisionClient(QObject *parent = nullptr, const QString &configPath = {});
    bool configured() const;
    const VisionConfig &config() const { return config_; }
    const QString &activeProfileId() const { return profiles_.activeId(); }
    const QString &configError() const { return profiles_.error(); }
    QString language() const { return profiles_.language(); }
    bool welcomeShown() const { return profiles_.welcomeShown(); }
    QString saveUi(const QString &language, bool welcomeShown) { return profiles_.saveUi(language, welcomeShown); }
    QVector<VisionProfile> profiles() const { return profiles_.list(); }
    bool hasKey(const QString &id) const;
    QString saveProfile(VisionProfile profile, const QString &apiKey);
    QString activateProfile(const QString &id);
    QString removeProfile(const QString &id);
    void suggest(const QImage &image);
    void detect(const QImage &image, const QString &instruction);
    static VisionInput prepare(const QImage &image);
    void detectAllowed(const VisionInput &input, const QStringList &classes);
    void cancel();

signals:
    void profileChanged();
    void suggestionsReady(const QStringList &labels);
    void boxesReady(const QVector<Annotation> &boxes);
    void failed(const Notice &message, const QString &details = {});

private:
    struct Response {
        QString text;
        Notice error;
        QString details;
    };
    bool beginRequest();
    void request(const QImage &image, const QString &instruction);
    void sendImage(const VisionInput &input, const QString &instruction, const QStringList &classes, const QImage &image);
    void post(const QJsonObject &body, std::function<void(const Response &)> finish);
    void classify(const QImage &image, QVector<Annotation> boxes, int start = 0);
    void deliver(QVector<Annotation> boxes);
    void translate(const QStringList &labels, std::function<void(const QHash<QString, QString> &)> finish);
    void loadActive(bool selectionChanged = false);
    BackgroundJob encoding_;
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> active_;
    VisionConfig config_;
    QByteArray apiKey_;
    VisionProfiles profiles_;
};

