#include "vision.h"

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#include <cmath>

namespace {
QString cleanLabel(const QJsonValue &value)
{
    const QString label = value.toString().simplified();
    return label.size() <= 80 ? label : QString{};
}

Annotation parseBox(const QJsonValue &value, const QSize &imageSize)
{
    const QJsonObject item = value.toObject();
    const auto coords = item.value("bbox_2d").toArray();
    const QString label = cleanLabel(item.value("label"));
    if (label.isEmpty() || coords.size() != 4)
        return {};
    for (const auto coord : coords) {
        const double number = coord.toDouble(-1);
        if (!coord.isDouble() || !std::isfinite(number) || number < 0 || number > 1000
            || std::floor(number) != number)
            return {};
    }

    const auto project = [&coords, &imageSize](int i) {
        return QPointF(coords[i].toDouble() * imageSize.width() / 1000.0,
                       coords[i + 1].toDouble() * imageSize.height() / 1000.0);
    };
    const QRectF bounds(project(0), project(2));
    return bounds.isValid() ? Annotation{bounds, label, false} : Annotation{};
}
}

VisionClient::VisionClient(QObject *parent)
    : QObject(parent)
{
    configure(qEnvironmentVariable("DASHSCOPE_WORKSPACE_ID"), qEnvironmentVariable("DASHSCOPE_API_KEY"));
}

bool VisionClient::configured() const { return !workspace_.isEmpty() && !apiKey_.isEmpty(); }

QString VisionClient::workspace() const { return workspace_; }

bool VisionClient::configure(const QString &workspace, const QString &apiKey)
{
    static const QRegularExpression validWorkspace(QStringLiteral("^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$"));
    static const QRegularExpression validKey(QStringLiteral("^[!-~]+$"));
    const QString id = workspace.trimmed();
    const QString key = apiKey.trimmed();
    if (!validWorkspace.match(id).hasMatch() || !validKey.match(key).hasMatch())
        return false;
    workspace_ = id;
    apiKey_ = key.toLatin1();
    return true;
}

void VisionClient::suggest(const QImage &image) { request(image, {}); }

void VisionClient::detect(const QImage &image, const QString &instruction) { request(image, instruction); }

void VisionClient::cancel()
{
    if (active_) {
        auto *reply = active_.data();
        active_.clear();
        reply->abort();
    }
}

void VisionClient::request(const QImage &image, const QString &instruction)
{
    cancel();
    if (!configured()) {
        emit failed(QStringLiteral("请先填写百炼业务空间 ID 和 API Key。"));
        return;
    }
    const bool suggestion = instruction.isEmpty();
    const QImage input = qMax(image.width(), image.height()) > 1536
        ? image.scaled(1536, 1536, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    if (!input.save(&buffer, "JPEG", 91)) {
        emit failed(QStringLiteral("无法编码模型输入图像。"));
        return;
    }

    const QString description = QStringLiteral(
        "List up to 12 distinct, visible object categories that are suitable for bounding-box annotation. "
        "Return short Chinese category nouns, without counts or duplicates. "
        "Output only a JSON object with this structure: {\"labels\":[\"类别\"]}.");
    const QString locate = QStringLiteral(
        "Perform visual grounding for the following instruction in Chinese or English. "
        "Return one object per matching visible instance. For each object return a short singular "
        "class label in the instruction language and bbox_2d = [x_min, y_min, x_max, y_max]. "
        "Use the Qwen normalized integer coordinate convention [0,999], relative to the full image. "
        "Output only JSON in the form {\"objects\":[{\"label\":\"class\",\"bbox_2d\":[10,20,200,300]}]}. "
        "Use an empty objects array if no instance matches.\nInstruction: %1").arg(instruction);
    const QString dataUrl = QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpeg.toBase64());
    const QJsonObject user{
        {"role", "user"}, {"content", QJsonArray{
            QJsonObject{{"type", "image_url"}, {"image_url", QJsonObject{{"url", dataUrl}}}},
            QJsonObject{{"type", "text"}, {"text", suggestion ? description : locate}}
        }}
    };
    const QJsonObject requestBody{
        {"model", "qwen3-vl-plus"}, {"stream", false}, {"enable_thinking", false},
        {"messages", QJsonArray{user}}, {"temperature", 0}, {"max_tokens", suggestion ? 256 : 4096}
    };
    const QUrl endpoint(QStringLiteral("https://%1.cn-beijing.maas.aliyuncs.com/compatible-mode/v1/chat/completions")
                        .arg(workspace_));
    QNetworkRequest http(endpoint);
    http.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    http.setRawHeader("Authorization", "Bearer " + apiKey_);
    http.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    http.setTransferTimeout(180000);
    auto *reply = network_.post(http, QJsonDocument(requestBody).toJson(QJsonDocument::Compact));
    active_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, suggestion, size = image.size(), key = apiKey_] {
        reply->deleteLater();
        if (active_ != reply)
            return;
        active_.clear();

        const QJsonObject response = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError) {
            QString detail = response.value("error").toObject().value("message").toString();
            if (detail.isEmpty())
                detail = response.value("message").toString(reply->errorString());
            detail.replace(QString::fromLatin1(key), QStringLiteral("••••"));
            emit failed(QStringLiteral("百炼请求失败。%1").arg(detail.simplified().left(240)));
            return;
        }
        const auto choices = response.value("choices").toArray();
        const auto completion = choices.isEmpty() ? QJsonObject{} : choices.first().toObject();
        if (completion.value("finish_reason").toString() == QStringLiteral("length")) {
            emit failed(QStringLiteral("模型输出达到长度上限。请缩小标注目标范围。"));
            return;
        }
        auto payload = completion.value("message").toObject().value("content").toString().trimmed();
        static const QRegularExpression fenced(QStringLiteral("^```(?:json)?\\s*(.*?)\\s*```$"),
                                               QRegularExpression::DotMatchesEverythingOption
                                                   | QRegularExpression::CaseInsensitiveOption);
        const auto match = fenced.match(payload);
        if (match.hasMatch())
            payload = match.captured(1);
        const QJsonObject result = QJsonDocument::fromJson(payload.toUtf8()).object();
        const auto entries = result.value(suggestion ? QStringLiteral("labels") : QStringLiteral("objects"));
        if (!entries.isArray()) {
            emit failed(QStringLiteral("模型没有返回有效的标注数据，请重试。"));
            return;
        }
        if (suggestion) {
            QStringList labels;
            for (const auto item : entries.toArray()) {
                const QString label = cleanLabel(item);
                if (!label.isEmpty() && !labels.contains(label, Qt::CaseInsensitive))
                    labels.append(label);
            }
            emit suggestionsReady(labels);
            return;
        }
        QVector<Annotation> boxes;
        for (const auto item : entries.toArray()) {
            const Annotation box = parseBox(item, size);
            if (!box.bounds.isValid()) {
                emit failed(QStringLiteral("模型返回了无效的框坐标，请重试。"));
                return;
            }
            boxes.append(box);
        }
        emit boxesReady(boxes);
    });
}
