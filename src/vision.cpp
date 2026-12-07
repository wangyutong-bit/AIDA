#include "vision.h"

#include "language.h"

#include "crops.h"
#include "protocol.h"

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>

#include <algorithm>
#include <utility>

namespace {
QByteArray encode(const QImage &image)
{
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "JPEG", 91) ? jpeg : QByteArray{};
}
}

VisionInput VisionClient::prepare(const QImage &image)
{
    if (image.isNull())
        return {};
    const QImage input = qMax(image.width(), image.height()) > 1536
        ? image.scaled(1536, 1536, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    return {image.size(), encode(input)};
}

void VisionClient::suggest(const QImage &image) { request(image, {}); }

void VisionClient::detect(const QImage &image, const QString &instruction) { request(image, instruction); }

void VisionClient::detectAllowed(const VisionInput &input, const QStringList &classes)
{
    const auto labels = QJsonDocument(QJsonArray::fromStringList(classes)).toJson(QJsonDocument::Compact);
    sendImage(input, QStringLiteral("Detect all visible instances belonging to these allowed classes: %1. "
        "Use the exact class names in the list. Omit uncertain instances and anything outside the list.")
        .arg(QString::fromUtf8(labels)), classes, {});
}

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
    sendImage(prepare(image), instruction, {}, image);
}

void VisionClient::sendImage(const VisionInput &input, const QString &instruction,
                             const QStringList &classes, const QImage &image)
{
    cancel();
    if (!configured()) {
        emit failed({QT_TRANSLATE_NOOP("L", "Set up an AI profile first."), {}});
        return;
    }
    const bool suggestion = instruction.isEmpty();
    if (input.jpeg.isEmpty()) {
        emit failed({QT_TRANSLATE_NOOP("L", "Could not encode the image for the model."), {}});
        return;
    }

    const QString description = QStringLiteral(
        "List up to 12 distinct, visible object categories that are suitable for bounding-box annotation. "
        "Use short, lowercase, singular English category names only, without counts or duplicates. "
        "Name the actual category and omit placeholders such as object, item, and unknown. "
        "Output JSON only, using this structure: {\"labels\":[\"dog\"]}.");
    const VisionProvider provider = config_.provider;
    const bool yFirst = provider == VisionProvider::Gemini;
    const QString field = yFirst ? QStringLiteral("box_2d") : QStringLiteral("bbox_2d");
    const QString order = yFirst ? QStringLiteral("y_min, x_min, y_max, x_max")
                                 : QStringLiteral("x_min, y_min, x_max, y_max");
    const auto coordinateRange = provider == VisionProvider::DashScope ? QStringLiteral("0–999")
                                                                      : QStringLiteral("0–1000");
    const QString rules = classes.isEmpty() ? QStringLiteral(
        "Perform visual grounding for the following instruction in Chinese or English. "
        "Return one object per matching visible instance. Always use a short, lowercase, singular "
        "English class label, even if the instruction is in Chinese. Name what the instance is, "
        "for example bicycle, tomato, or traffic cone. Never use object, item, or unknown as a label. "
        "Use an empty label if the instance cannot be identified. ") : QStringLiteral(
        "Return one object per visible instance of an allowed class. Ignore generic labels such as object. ");
    const QString locate = rules + QStringLiteral(
        "Return %1 = [%2]. "
        "Use integer coordinates normalized to %3 relative to the full image. "
        "Return a raw JSON object without Markdown fences or explanations. "
        "Use this schema: {\"objects\":[{\"label\":\"bicycle\",\"%1\":[10,20,200,300]}]}. "
        "This is a format example. Put label and %1 directly on each item; never use the class name as a key. "
        "Use an empty objects array if no instance matches.\nInstruction: %4").arg(field, order, coordinateRange, instruction);
    post(Protocol::body(config_, suggestion ? description : locate, input.jpeg, suggestion),
         [this, suggestion, image, yFirst, classes, size = input.size](const Response &response) {
        if (!response.error.isEmpty()) {
            emit failed(response.error, response.details);
            return;
        }
        const auto entries = Protocol::items(response.text, suggestion);
        if (!entries.isArray()) {
            emit failed({suggestion ? QT_TRANSLATE_NOOP("L", "The model response does not contain a readable object list.")
                                    : QT_TRANSLATE_NOOP("L", "The model response does not contain readable box JSON."), {}},
                        response.details);
            return;
        }

        const auto items = entries.toArray();
        if (!suggestion) {
            QVector<Annotation> boxes;
            for (const auto item : items) {
                auto box = Protocol::box(item, size, yFirst);
                if (!classes.isEmpty()) {
                    const auto label = item.toObject().value("label").toString().simplified();
                    if (label.isEmpty() || sameCategory(label, QStringLiteral("object")))
                        continue;
                    const auto match = std::find_if(classes.cbegin(), classes.cend(), [&label](const QString &name) {
                        return sameCategory(label, name);
                    });
                    if (match == classes.cend())
                        continue;
                    box.label = *match;
                }
                if (!box.bounds.isValid()) {
                    emit failed({QT_TRANSLATE_NOOP("L", "The suggested boxes have invalid coordinates."), {}},
                                response.details);
                    return;
                }
                boxes.append(box);
            }
            if (classes.isEmpty())
                classify(image, std::move(boxes));
            else
                emit boxesReady(boxes);
            return;
        }
        QStringList names;
        for (const auto item : items) {
            const auto label = Protocol::label(item);
            if (!label.isEmpty())
                names.append(label);
        }
        translate(names, [this, names, details = response.details](const QHash<QString, QString> &resolved) {
            QStringList labels;
            for (const QString &name : names) {
                const auto label = resolved.value(name);
                if (!label.isEmpty() && !labels.contains(label))
                    labels.append(label);
            }
            if (labels.isEmpty() && !names.isEmpty()) {
                emit failed({QT_TRANSLATE_NOOP("L", "Could not convert the model’s labels to English."), {}}, details);
                return;
            }
            emit suggestionsReady(labels);
        });
    });
}

void VisionClient::classify(const QImage &image, QVector<Annotation> boxes, int start)
{
    Crops crops(image, boxes, start);
    const auto jpeg = crops.image().isNull() ? QByteArray{} : encode(crops.image());
    if (jpeg.isEmpty()) {
        deliver(std::move(boxes));
        return;
    }

    const QString prompt = QStringLiteral(
        "Identify what is shown in each numbered image crop. The printed number above each crop is its ID. "
        "Use the most specific short, singular English class name you can identify from that crop. "
        "Leave the label empty if uncertain. Never use generic labels such as object, item, or unknown. "
        "Return only JSON in the form {\"labels\":[{\"id\":1,\"label\":\"bicycle\"}]}. "
        "The example is only the format. Use the exact crop IDs and actual classes from the image.");
    post(Protocol::body(config_, prompt, jpeg, false),
         [this, image, boxes = std::move(boxes), crops = std::move(crops)](const Response &response) mutable {
        if (response.error.isEmpty()) {
            for (const auto item : Protocol::items(response.text, true).toArray()) {
                const auto result = item.toObject();
                const auto value = result.value("id");
                const int id = value.isString() ? value.toString().toInt() : value.toInt();
                if (id > 0 && crops.has(id - 1) && boxes[id - 1].label.isEmpty())
                    boxes[id - 1].label = Protocol::label(result);
            }
        }
        classify(image, std::move(boxes), crops.next());
    });
}

void VisionClient::deliver(QVector<Annotation> boxes)
{
    QStringList labels;
    labels.reserve(boxes.size());
    for (const auto &box : boxes)
        labels.append(box.label);
    translate(labels, [this, boxes = std::move(boxes)](const QHash<QString, QString> &resolved) mutable {
        for (auto &box : boxes)
            box.label = resolved.value(box.label);
        emit boxesReady(boxes);
    });
}

void VisionClient::translate(const QStringList &labels, std::function<void(const QHash<QString, QString> &)> finish)
{
    QHash<QString, QString> resolved;
    QSet<QString> untranslated;
    for (const auto &label : labels) {
        if (label.isEmpty() || resolved.contains(label) || untranslated.contains(label))
            continue;
        const QString english = Protocol::english(label);
        if (english.isEmpty())
            untranslated.insert(label);
        else
            resolved.insert(label, english);
    }
    if (untranslated.isEmpty()) {
        finish(resolved);
        return;
    }

    const auto source = QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(untranslated.values()))
                                              .toJson(QJsonDocument::Compact));
    const QString prompt = QStringLiteral(
        "Translate the following object category names to short, singular English labels. "
        "Copy each source string exactly. Return only JSON using this structure: "
        "{\"labels\":[{\"source\":\"original\",\"label\":\"english\"}]}.\nInput: %1").arg(source);
    post(Protocol::body(config_, prompt, {}, false),
         [resolved = std::move(resolved), untranslated = std::move(untranslated),
          finish = std::move(finish)](const Response &response) mutable {
        if (response.error.isEmpty()) {
            for (const auto item : Protocol::items(response.text, true).toArray()) {
                const auto object = item.toObject();
                const auto original = object.value("source").toString();
                const auto english = Protocol::label(object.value("label"));
                if (untranslated.contains(original) && isEnglishCategory(english))
                    resolved.insert(original, english.toLower());
            }
        }
        finish(resolved);
    });
}

void VisionClient::post(const QJsonObject &body, std::function<void(const Response &)> finish)
{
    const auto api = config_.api();
    const auto key = apiKey_;
    QNetworkRequest http(Protocol::url(config_));
    http.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (api == VisionApi::Gemini) {
        http.setRawHeader("x-goog-api-key", key);
    } else if (api == VisionApi::AnthropicMessages) {
        http.setRawHeader("x-api-key", key);
        http.setRawHeader("anthropic-version", "2023-06-01");
    } else {
        http.setRawHeader("Authorization", "Bearer " + key);
    }
    http.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    http.setTransferTimeout(180000);
    auto *reply = network_.post(http, QJsonDocument(body).toJson(QJsonDocument::Compact));
    active_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, api, key, finish = std::move(finish)] {
        reply->deleteLater();
        if (active_ != reply)
            return;
        active_.clear();

        const QByteArray raw = reply->readAll();
        const QJsonDocument document = QJsonDocument::fromJson(raw);
        const QJsonObject response = document.object();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
            QString detail = response.value("error").toObject().value("message").toString();
            if (detail.isEmpty())
                detail = response.value("message").toString();
            if (detail.isEmpty())
                detail = status ? QStringLiteral("HTTP %1").arg(status) : reply->errorString();
            detail.replace(QString::fromLatin1(key), QStringLiteral("••••"));
            finish({{}, {QT_TRANSLATE_NOOP("L", "AI request failed. %1"), {detail.simplified().left(240)}}, {}});
            return;
        }
        const auto completion = document.isArray() && api == VisionApi::OpenAIChat
            ? Protocol::Reply{QString::fromUtf8(raw), false} : Protocol::reply(response, api);
        auto details = completion.text.trimmed();
        if (details.isEmpty())
            details = QString::fromUtf8(raw).trimmed();
        details.replace(QString::fromLatin1(key), QStringLiteral("••••"));
        details = details.left(2000);
        const Notice error = completion.truncated
            ? Notice{QT_TRANSLATE_NOOP("L", "The model reached its output limit."), {}} : Notice{};
        finish({completion.text, error, details});
    });
}
