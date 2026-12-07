#include "mock_vision.h"

#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>

MockVision::MockVision()
{
    connect(&server_, &QTcpServer::newConnection, this, [this] {
        while (auto *socket = server_.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket, bytes = QByteArray{}]() mutable {
                receive(socket, bytes);
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

bool MockVision::listen() { return server_.listen(QHostAddress::LocalHost); }

QString MockVision::url() const { return QStringLiteral("http://127.0.0.1:%1/v1").arg(server_.serverPort()); }

QColor MockVision::color(int number)
{
    switch (number) {
    case 1: return QColor(220, 15, 25);
    case 2: return QColor(20, 210, 30);
    case 10: return QColor(20, 35, 220);
    case 21: return QColor(210, 200, 15);
    default: return Qt::black;
    }
}

QList<int> MockVision::images() const
{
    QList<int> result;
    for (const auto &request : requests_)
        result.append(request.image);
    return result;
}

void MockVision::receive(QTcpSocket *socket, QByteArray &bytes)
{
    bytes += socket->readAll();
    const auto end = bytes.indexOf("\r\n\r\n");
    if (end < 0)
        return;
    int length = 0;
    const auto headers = bytes.left(end).split('\n');
    Request request;
    request.socket = socket;
    request.path = headers.front().split(' ').value(1);
    for (const auto &line : headers) {
        if (line.toLower().startsWith("content-length:"))
            length = line.mid(15).trimmed().toInt();
        if (line.toLower().startsWith("authorization:"))
            request.authorization = line.mid(14).trimmed();
        if (line.toLower().startsWith("x-api-key:"))
            request.anthropicKey = line.mid(10).trimmed();
        if (line.toLower().startsWith("anthropic-version:"))
            request.anthropicVersion = line.mid(18).trimmed();
    }
    if (bytes.size() < end + 4 + length)
        return;
    const auto body = QJsonDocument::fromJson(bytes.mid(end + 4, length)).object();
    request.body = body;
    bytes.clear();
    request.model = body.value("model").toString();
    const auto parts = body.value("messages").toArray().first().toObject().value("content").toArray();
    for (const auto &part : parts) {
        const auto object = part.toObject();
        if (object.value("type") == QStringLiteral("text"))
            request.prompt = object.value("text").toString();
        const auto url = object.value("image_url").toObject().value("url").toString();
        const auto encoded = object.value("type").toString() == QStringLiteral("image")
            ? object.value("source").toObject().value("data").toString() : url.section(u',', 1);
        const auto image = QImage::fromData(QByteArray::fromBase64(encoded.toLatin1()), "JPEG");
        if (image.isNull())
            continue;
        const auto pixel = image.pixelColor(0, 0);
        for (const int number : {1, 2, 10, 21}) {
            const auto expected = color(number);
            if (qAbs(pixel.red() - expected.red()) + qAbs(pixel.green() - expected.green())
                + qAbs(pixel.blue() - expected.blue()) < 30)
                request.image = number;
        }
    }
    requests_.append(request);
}

void MockVision::send(int request, const QByteArray &status, const QByteArray &body)
{
    auto *socket = requests_.at(request).socket.data();
    if (!socket)
        return;
    socket->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: "
                  + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
}

void MockVision::reply(int request, const QJsonArray &boxes)
{
    send(request, "200 OK", QJsonDocument(QJsonObject{{"objects", boxes}}).toJson(QJsonDocument::Compact));
}

void MockVision::replyContent(int request, const QString &content)
{
    const QJsonObject choice{{"message", QJsonObject{{"content", content}}}};
    const QJsonObject response{{"choices", QJsonArray{choice}}};
    replyJson(request, response);
}

void MockVision::replyJson(int request, const QJsonObject &body)
{
    send(request, "200 OK", QJsonDocument(body).toJson(QJsonDocument::Compact));
}

void MockVision::fail(int request)
{
    send(request, "500 Error", R"({"error":{"message":"fixture failure"}})");
}
