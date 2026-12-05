#pragma once

#include "annotation.h"

#include <QNetworkAccessManager>
#include <QPointer>
#include <QVector>

class QImage;
class QNetworkReply;

class VisionClient : public QObject {
    Q_OBJECT

public:
    explicit VisionClient(QObject *parent = nullptr);
    bool configured() const;
    QString workspace() const;
    bool configure(const QString &workspace, const QString &apiKey);
    void suggest(const QImage &image);
    void detect(const QImage &image, const QString &instruction);
    void cancel();

signals:
    void suggestionsReady(const QStringList &labels);
    void boxesReady(const QVector<Annotation> &boxes);
    void failed(const QString &message);

private:
    void request(const QImage &image, const QString &instruction);
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> active_;
    QString workspace_;
    QByteArray apiKey_;
};

