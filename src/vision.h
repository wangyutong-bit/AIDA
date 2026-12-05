#pragma once

#include "annotation.h"

#include <QNetworkAccessManager>
#include <QHash>
#include <QPointer>
#include <QSize>
#include <QVector>

#include <functional>

class QImage;
class QJsonObject;
class QNetworkReply;

enum class VisionProvider { DashScope, OpenAI, Gemini, Compatible };

struct VisionConfig {
    VisionProvider provider;
    QString address;
    QString model;
};

struct VisionProfile {
    QString id;
    QString name;
    VisionConfig config;
};

struct VisionInput {
    QSize size;
    QByteArray jpeg;
};

QString providerName(VisionProvider provider);

class VisionClient : public QObject {
    Q_OBJECT

public:
    explicit VisionClient(QObject *parent = nullptr);
    bool configured() const;
    const VisionConfig &config() const { return config_; }
    const QString &activeProfileId() const { return profileId_; }
    static VisionConfig savedConfig(VisionProvider provider);
    static QVector<VisionProfile> profiles();
    QString saveProfile(VisionProfile profile, const QString &apiKey);
    void suggest(const QImage &image);
    void detect(const QImage &image, const QString &instruction);
    static VisionInput prepare(const QImage &image);
    void detectAllowed(const VisionInput &input, const QStringList &classes);
    void cancel();

signals:
    void suggestionsReady(const QStringList &labels);
    void boxesReady(const QVector<Annotation> &boxes);
    void failed(const QString &message, const QString &details = {});

private:
    struct Response {
        QString text;
        QString error;
        QString details;
    };
    void request(const QImage &image, const QString &instruction);
    void sendImage(const VisionInput &input, const QString &instruction, const QStringList &classes, const QImage &image);
    void post(const QJsonObject &body, std::function<void(const Response &)> finish);
    void classify(const QImage &image, QVector<Annotation> boxes, int start = 0);
    void deliver(QVector<Annotation> boxes);
    void translate(const QStringList &labels, std::function<void(const QHash<QString, QString> &)> finish);
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> active_;
    VisionConfig config_;
    QString profileId_;
    QByteArray apiKey_;
    QHash<QString, QByteArray> sessionKeys_;
};

