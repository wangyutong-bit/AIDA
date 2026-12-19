#include "protocol.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace {
QString contentText(const QJsonValue &content, bool rawArray = true)
{
    if (content.isString())
        return content.toString();
    if (content.isObject())
        return QString::fromUtf8(QJsonDocument(content.toObject()).toJson(QJsonDocument::Compact));
    if (content.isArray()) {
        QString text;
        for (const auto part : content.toArray()) {
            const auto object = part.toObject();
            if (!object.value("thought").toBool())
                text += object.value("text").toString();
        }
        if (!text.isEmpty() || !rawArray)
            return text;
        return QString::fromUtf8(QJsonDocument(content.toArray()).toJson(QJsonDocument::Compact));
    }
    return {};
}

bool hasCoordinates(const QJsonObject &object)
{
    return object.value("bbox_2d").isArray() || object.value("box_2d").isArray();
}

QJsonObject coordinatesFrom(const QJsonObject &item)
{
    if (hasCoordinates(item))
        return item;
    const auto label = item.value("label").toString().simplified();
    if (label.isEmpty())
        return {};
    for (auto field = item.constBegin(); field != item.constEnd(); ++field) {
        if (sameCategory(label, field.key().simplified()) && hasCoordinates(field.value().toObject()))
            return field.value().toObject();
    }
    return {};
}

QJsonValue entriesFrom(const QString &text, bool suggestions)
{
    const auto doc = QJsonDocument::fromJson(text.toUtf8());
    if (doc.isArray())
        return doc.array();
    const auto object = doc.object();
    const QStringList fields = suggestions ? QStringList{QStringLiteral("labels"), QStringLiteral("objects")}
        : QStringList{QStringLiteral("objects"), QStringLiteral("boxes"), QStringLiteral("detections"),
                      QStringLiteral("annotations")};
    for (const auto &field : fields) {
        if (object.value(field).isArray())
            return object.value(field);
    }
    if (!suggestions && !coordinatesFrom(object).isEmpty())
        return QJsonArray{object};
    return {};
}

}

QUrl Protocol::url(const VisionConfig &config)
{
    QUrl url(config.address, QUrl::StrictMode);
    const bool loopback = url.host() == QStringLiteral("localhost") || QHostAddress(url.host()).isLoopback();
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment())
        return {};
    if (url.scheme() != QStringLiteral("https") && !(url.scheme() == QStringLiteral("http") && loopback))
        return {};

    QString path = url.path();
    while (path.endsWith(u'/'))
        path.chop(1);
    const auto api = config.api();
    if (api == VisionApi::Gemini) {
        static const QRegularExpression modelId(QStringLiteral("^[a-zA-Z0-9_.-]+$"));
        if (!modelId.match(config.model).hasMatch() || config.model == QStringLiteral(".") || config.model == QStringLiteral(".."))
            return {};
        const QString modelPath = QStringLiteral("/%1:generateContent").arg(config.model);
        if (path.endsWith(QStringLiteral(":generateContent"))) {
            if (!path.endsWith(modelPath))
                return {};
        } else {
            if (!path.endsWith(QStringLiteral("/models")))
                path += QStringLiteral("/models");
            path += modelPath;
        }
    } else {
        static const QRegularExpression versionedBase(QStringLiteral("/v[0-9]+(?:beta[0-9]*)?$"));
        const bool messages = api == VisionApi::AnthropicMessages;
        if (messages && path.isEmpty())
            path = QStringLiteral("/v1");
        if (path.isEmpty() || versionedBase.match(path).hasMatch())
            path += messages ? QStringLiteral("/messages") : QStringLiteral("/chat/completions");
    }
    url.setPath(path);
    return url;
}

bool Protocol::knownTextOnly(const VisionConfig &config)
{
    const auto endpoint = url(config);
    return endpoint.scheme() == QStringLiteral("https") && endpoint.host() == QStringLiteral("api.deepseek.com")
        && config.model.trimmed() == QStringLiteral("deepseek-v4-pro");
}

QString Protocol::imagePrompt(VisionProvider provider, const QString &instruction, bool restricted)
{
    if (instruction.isEmpty())
        return QStringLiteral(
            "List up to 12 distinct, visible object categories that are suitable for bounding-box annotation. "
            "Use short, lowercase, singular English category names only, without counts or duplicates. "
            "Name the actual category and omit placeholders such as object, item, and unknown. "
            "Output JSON only, using this structure: {\"labels\":[\"dog\"]}.");
    const bool yFirst = provider == VisionProvider::Gemini;
    const QString field = yFirst ? QStringLiteral("box_2d") : QStringLiteral("bbox_2d");
    const QString order = yFirst ? QStringLiteral("y_min, x_min, y_max, x_max")
                                 : QStringLiteral("x_min, y_min, x_max, y_max");
    const auto coordinateRange = provider == VisionProvider::DashScope ? QStringLiteral("0–999")
                                                                      : QStringLiteral("0–1000");
    const QString rules = !restricted ? QStringLiteral(
        "Perform visual grounding for the following instruction in Chinese or English. "
        "Return one object per matching visible instance. Always use a short, lowercase, singular "
        "English class label, even if the instruction is in Chinese. Name what the instance is, "
        "for example bicycle, tomato, or traffic cone. Never use object, item, or unknown as a label. "
        "Use an empty label if the instance cannot be identified. ") : QStringLiteral(
        "Return one object per visible instance of an allowed class. Ignore generic labels such as object. ");
    return rules + QStringLiteral(
        "Return %1 = [%2]. "
        "Use integer coordinates normalized to %3 relative to the full image. "
        "Return a raw JSON object without Markdown fences or explanations. "
        "Use this schema: {\"objects\":[{\"label\":\"bicycle\",\"%1\":[10,20,200,300]}]}. "
        "This is a format example. Put label and %1 directly on each item; never use the class name as a key. "
        "Use an empty objects array if no instance matches.\nInstruction: %4").arg(field, order, coordinateRange, instruction);
}

std::optional<QVector<Annotation>> Protocol::detections(const QJsonArray &items, const QSize &size,
                                                        VisionProvider provider, const QStringList &classes)
{
    QVector<Annotation> boxes;
    boxes.reserve(items.size());
    for (const auto item : items) {
        auto candidate = box(item, size, provider == VisionProvider::Gemini);
        if (!classes.isEmpty()) {
            const auto name = item.toObject().value("label").toString().simplified();
            if (name.isEmpty() || sameCategory(name, QStringLiteral("object")))
                continue;
            const auto match = std::find_if(classes.cbegin(), classes.cend(), [&name](const QString &label) {
                return sameCategory(label, name);
            });
            if (match == classes.cend())
                continue;
            candidate.label = *match;
        }
        if (!candidate.bounds.isValid())
            return std::nullopt;
        boxes.append(std::move(candidate));
    }
    return boxes;
}

QJsonObject Protocol::body(const VisionConfig &config, const QString &prompt, const QByteArray &jpeg, bool suggestions)
{
    const auto image = QString::fromLatin1(jpeg.toBase64());
    const auto api = config.api();
    if (api == VisionApi::Gemini) {
        QJsonArray parts;
        if (!jpeg.isEmpty())
            parts.append(QJsonObject{{"inlineData", QJsonObject{{"mimeType", "image/jpeg"}, {"data", image}}}});
        parts.append(QJsonObject{{"text", prompt}});
        return {{"contents", QJsonArray{QJsonObject{{"role", "user"}, {"parts", parts}}}},
                {"generationConfig", QJsonObject{{"responseMimeType", "application/json"},
                                                 {"maxOutputTokens", suggestions ? 1024 : 4096}}}};
    }
    QJsonArray content;
    const QJsonObject text{{"type", "text"}, {"text", prompt}};
    if (api == VisionApi::AnthropicMessages) {
        if (!jpeg.isEmpty()) {
            const QJsonObject source{{"type", "base64"}, {"media_type", "image/jpeg"}, {"data", image}};
            content.append(QJsonObject{{"type", "image"}, {"source", source}});
        }
        content.append(text);
        return {{"model", config.model}, {"max_tokens", suggestions ? 1024 : 4096},
                {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", content}}}}};
    }
    if (!jpeg.isEmpty())
        content.append(QJsonObject{{"type", "image_url"},
                                   {"image_url", QJsonObject{{"url", QStringLiteral("data:image/jpeg;base64,") + image}}}});
    if (config.provider == VisionProvider::OpenRouter)
        content.prepend(text);
    else
        content.append(text);
    QJsonObject body{{"model", config.model}, {"stream", false},
                     {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", content}}}}};
    if (config.provider == VisionProvider::OpenAI)
        body.insert("max_completion_tokens", suggestions ? 1024 : 4096);
    if (config.provider == VisionProvider::DashScope) {
        body.insert("enable_thinking", false);
        body.insert("max_tokens", suggestions ? 256 : 4096);
    }
    return body;
}

Protocol::Reply Protocol::reply(const QJsonObject &response, VisionApi api)
{
    if (api == VisionApi::AnthropicMessages) {
        QString text;
        for (const auto item : response.value("content").toArray()) {
            const auto block = item.toObject();
            if (block.value("type").toString() == QStringLiteral("text"))
                text += block.value("text").toString();
        }
        return {text, response.value("stop_reason").toString() == QStringLiteral("max_tokens")};
    }
    if (api == VisionApi::Gemini) {
        const auto candidates = response.value("candidates").toArray();
        const auto candidate = candidates.isEmpty() ? QJsonObject{} : candidates.first().toObject();
        const auto parts = candidate.value("content").toObject().value("parts");
        return {contentText(parts, false), candidate.value("finishReason").toString() == QStringLiteral("MAX_TOKENS")};
    }
    const auto choices = response.value("choices").toArray();
    if (choices.isEmpty()) {
        const auto message = response.value("message").toObject().value("content");
        return {contentText(message.isUndefined() ? QJsonValue(response) : message), false};
    }
    const auto choice = choices.first().toObject();
    return {contentText(choice.value("message").toObject().value("content")),
            choice.value("finish_reason").toString() == QStringLiteral("length")};
}

QJsonValue Protocol::items(QString text, bool suggestions)
{
    static const QRegularExpression thinking(QStringLiteral("<think\\b[^>]*>.*?</think>"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression fenced(QStringLiteral("```(?:json)?\\s*(.*?)\\s*```"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    text.remove(thinking);
    if (text.contains(QStringLiteral("<think"), Qt::CaseInsensitive))
        return {};
    if (const auto direct = entriesFrom(text, suggestions); direct.isArray())
        return direct;
    auto blocks = fenced.globalMatch(text);
    while (blocks.hasNext()) {
        if (const auto entries = entriesFrom(blocks.next().captured(1), suggestions); entries.isArray())
            return entries;
    }

    // Find a complete JSON value in prose, respecting quoted braces and escape sequences.
    QString closing;
    qsizetype start = 0;
    bool quoted = false;
    bool escaped = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text[i];
        if (quoted) {
            if (ch == u'"' && !escaped)
                quoted = false;
            escaped = ch == u'\\' && !escaped;
        } else if (ch == u'{' || ch == u'[') {
            if (closing.isEmpty())
                start = i;
            closing.append(ch == u'{' ? u'}' : u']');
        } else if (!closing.isEmpty() && ch == u'"') {
            quoted = true;
        } else if (!closing.isEmpty() && (ch == u'}' || ch == u']')) {
            if (closing.back() != ch) {
                closing.clear();
                continue;
            }
            closing.chop(1);
            if (closing.isEmpty()) {
                if (const auto entries = entriesFrom(text.mid(start, i - start + 1), suggestions); entries.isArray())
                    return entries;
            }
        }
    }
    return {};
}

QString Protocol::label(const QJsonValue &value)
{
    const QString label = (value.isObject() ? value.toObject().value("label").toString()
                                           : value.toString()).simplified();
    static const QStringList generic{
        QStringLiteral("object"), QStringLiteral("objects"), QStringLiteral("item"), QStringLiteral("items"),
        QStringLiteral("thing"), QStringLiteral("things"), QStringLiteral("unknown"), QStringLiteral("unidentified"),
        QStringLiteral("generic object"), QStringLiteral("unknown object"), QStringLiteral("unidentified object"),
        QStringLiteral("class"), QStringLiteral("class name"), QStringLiteral("target"),
        QStringLiteral("物体"), QStringLiteral("物件"), QStringLiteral("对象"), QStringLiteral("目标"),
        QStringLiteral("东西"), QStringLiteral("未知")
    };
    if (generic.contains(label, Qt::CaseInsensitive))
        return {};
    return label.size() <= 80 ? label : QString{};
}

QString Protocol::english(const QString &label)
{
    if (isEnglishCategory(label))
        return label.toLower();

    static const QHash<QString, QString> common{
        {QStringLiteral("人"), QStringLiteral("person")},
        {QStringLiteral("行人"), QStringLiteral("person")},
        {QStringLiteral("人物"), QStringLiteral("person")},
        {QStringLiteral("男性"), QStringLiteral("man")},
        {QStringLiteral("女性"), QStringLiteral("woman")},
        {QStringLiteral("孩子"), QStringLiteral("child")},
        {QStringLiteral("狗"), QStringLiteral("dog")},
        {QStringLiteral("小狗"), QStringLiteral("dog")},
        {QStringLiteral("犬"), QStringLiteral("dog")},
        {QStringLiteral("猫"), QStringLiteral("cat")},
        {QStringLiteral("小猫"), QStringLiteral("cat")},
        {QStringLiteral("貓"), QStringLiteral("cat")},
        {QStringLiteral("鸟"), QStringLiteral("bird")},
        {QStringLiteral("汽车"), QStringLiteral("car")},
        {QStringLiteral("汽車"), QStringLiteral("car")},
        {QStringLiteral("轿车"), QStringLiteral("car")},
        {QStringLiteral("卡车"), QStringLiteral("truck")},
        {QStringLiteral("公交车"), QStringLiteral("bus")},
        {QStringLiteral("自行车"), QStringLiteral("bicycle")},
        {QStringLiteral("摩托车"), QStringLiteral("motorcycle")},
        {QStringLiteral("红绿灯"), QStringLiteral("traffic light")},
        {QStringLiteral("交通灯"), QStringLiteral("traffic light")},
        {QStringLiteral("椅子"), QStringLiteral("chair")},
        {QStringLiteral("桌子"), QStringLiteral("table")},
        {QStringLiteral("杯子"), QStringLiteral("cup")},
        {QStringLiteral("瓶子"), QStringLiteral("bottle")},
        {QStringLiteral("马桶"), QStringLiteral("toilet")},
        {QStringLiteral("馬桶"), QStringLiteral("toilet")},
        {QStringLiteral("眼睛"), QStringLiteral("eye")},
        {QStringLiteral("鼻子"), QStringLiteral("nose")},
        {QStringLiteral("耳朵"), QStringLiteral("ear")},
        {QStringLiteral("嘴巴"), QStringLiteral("mouth")},
        {QStringLiteral("番茄"), QStringLiteral("tomato")},
        {QStringLiteral("西红柿"), QStringLiteral("tomato")},
        {QStringLiteral("西紅柿"), QStringLiteral("tomato")},
        {QStringLiteral("苹果"), QStringLiteral("apple")},
        {QStringLiteral("蘋果"), QStringLiteral("apple")}
    };
    return common.value(label);
}

Annotation Protocol::box(const QJsonValue &value, const QSize &imageSize, bool preferYFirst)
{
    const QJsonObject item = value.toObject();
    const auto coordinates = coordinatesFrom(item);
    const auto xy = coordinates.value("bbox_2d");
    const auto yx = coordinates.value("box_2d");
    const bool yFirst = yx.isArray() && (preferYFirst || !xy.isArray());
    const auto coords = (yFirst ? yx : xy).toArray();
    const QString label = Protocol::label(item.value("label"));
    if (coords.size() != 4)
        return {};
    for (const auto coord : coords) {
        const double number = coord.toDouble(-1);
        if (!coord.isDouble() || !std::isfinite(number) || number < 0 || number > 1000
            || std::floor(number) != number)
            return {};
    }

    const auto project = [&coords, &imageSize, yFirst](int i) {
        const int x = yFirst ? i + 1 : i;
        const int y = yFirst ? i : i + 1;
        return QPointF(coords[x].toDouble() * imageSize.width() / 1000.0,
                       coords[y].toDouble() * imageSize.height() / 1000.0);
    };
    const QRectF bounds(project(0), project(2));
    return bounds.isValid() ? Annotation{bounds, isEnglishCategory(label) ? label.toLower() : label, false}
                            : Annotation{};
}
