#pragma once

#include <QColor>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QTcpServer>

class QTcpSocket;

class MockVision : public QObject {
public:
    struct Request {
        int image = 0;
        QString prompt;
        QPointer<QTcpSocket> socket;
        QByteArray path;
        QByteArray authorization;
        QByteArray anthropicKey;
        QByteArray anthropicVersion;
        QString model;
        QJsonObject body;
    };

    MockVision();
    bool listen();
    QString url() const;
    QList<int> images() const;
    const QList<Request> &requests() const { return requests_; }
    void reply(int request, const QJsonArray &boxes);
    void replyContent(int request, const QString &content);
    void replyJson(int request, const QJsonObject &body);
    void fail(int request);

    static QColor color(int number);

private:
    void receive(QTcpSocket *socket, QByteArray &bytes);
    void send(int request, const QByteArray &status, const QByteArray &body);
    QTcpServer server_;
    QList<Request> requests_;
};
