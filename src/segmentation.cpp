#include "segmentation.h"

#include "contour.h"
#include "language.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifdef AIDA_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>

#include <array>
#include <cmath>
#include <memory>
#include <mutex>

namespace {
constexpr int inputSize = 1024;
constexpr int maskSize = 256;

class Sam {
public:
    explicit Sam(const QString &directory)
    {
        const QDir models(directory);
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(4);
#ifdef Q_OS_WIN
        const auto path = [&](const QString &file) { return models.filePath(file).toStdWString(); };
#else
        const auto path = [&](const QString &file) { return QFile::encodeName(models.filePath(file)); };
#endif
        encoder_ = Ort::Session(env_, path(QStringLiteral("encoder.onnx")).data(), options);
        decoder_ = Ort::Session(env_, path(QStringLiteral("decoder.onnx")).data(), options);
    }

    QList<QPolygonF> run(const QImage &image, const QRectF &bounds)
    {
        const auto box = bounds.intersected(QRectF(QPointF{}, QSizeF(image.size())));
        if (box.isEmpty())
            return {};
        if (image.cacheKey() != imageKey_)
            encode(image);

        const double xScale = double(inputSize) / image.width();
        const double yScale = double(inputSize) / image.height();
        std::array<float, 4> points{float(box.left() * xScale), float(box.top() * yScale),
                                   float(box.right() * xScale), float(box.bottom() * yScale)};
        std::array<int64_t, 2> labels{2, 3};
        const std::array<int64_t, 3> pointsShape{1, 2, 2};
        const std::array<int64_t, 2> labelsShape{1, 2};
        Ort::Value inputs[] = {Ort::Value{nullptr}, Ort::Value{nullptr}, Ort::Value{nullptr},
            Ort::Value::CreateTensor<float>(memory_, points.data(), points.size(), pointsShape.data(), pointsShape.size()),
            Ort::Value::CreateTensor<int64_t>(memory_, labels.data(), labels.size(), labelsShape.data(), labelsShape.size())};
        // The views borrow the cached encoder outputs for this decoder call.
        for (size_t i = 0; i < features_.size(); ++i) {
            const auto info = features_[i].GetTensorTypeAndShapeInfo();
            const auto shape = info.GetShape();
            inputs[i] = Ort::Value::CreateTensor<float>(memory_, features_[i].GetTensorMutableData<float>(),
                                                        info.GetElementCount(), shape.data(), shape.size());
        }
        const char *inputNames[] = {featureNames_[0], featureNames_[1], featureNames_[2], "point_coords", "point_labels"};
        const char *outputNames[] = {"mask_logits"};
        const auto outputs = decoder_.Run(Ort::RunOptions{nullptr}, inputNames, inputs, 5, outputNames, 1);
        const auto info = outputs.front().GetTensorTypeAndShapeInfo();
        if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
            || info.GetShape() != std::vector<int64_t>{1, 4, maskSize, maskSize})
            throw std::runtime_error("Unexpected SAM 2.1 decoder output.");

        // Index zero is the box-prompt single-mask result.
        return trace(outputs.front().GetTensorData<float>(), image.size());
    }

private:
    void encode(const QImage &image)
    {
        constexpr std::array<float, 3> mean{0.485f, 0.456f, 0.406f};
        constexpr std::array<float, 3> stddev{0.229f, 0.224f, 0.225f};
        constexpr int plane = inputSize * inputSize;
        const auto scaled = image.convertToFormat(QImage::Format_RGB888).scaled(inputSize, inputSize,
            Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (scaled.isNull())
            throw std::bad_alloc();
        std::vector<float> pixels(3 * plane);
        for (int y = 0; y < inputSize; ++y) {
            const auto *row = scaled.constScanLine(y);
            for (int x = 0; x < inputSize; ++x) {
                for (int c = 0; c < 3; ++c)
                    pixels[c * plane + y * inputSize + x] = (row[3 * x + c] / 255.f - mean[c]) / stddev[c];
            }
        }
        const std::array<int64_t, 4> shape{1, 3, inputSize, inputSize};
        const auto input = Ort::Value::CreateTensor<float>(memory_, pixels.data(), pixels.size(), shape.data(), shape.size());
        const char *names[] = {"image"};
        features_ = encoder_.Run(Ort::RunOptions{nullptr}, names, &input, 1, featureNames_.data(), featureNames_.size());
        imageKey_ = image.cacheKey();
    }

    // Interpolate logits before thresholding to preserve the original edge positions.
    static QList<QPolygonF> trace(const float *logits, const QSize &original)
    {
        QSize size = original;
        if (qMax(size.width(), size.height()) > inputSize) {
            size.scale(inputSize, inputSize, Qt::KeepAspectRatio);
            size = size.expandedTo(QSize(1, 1));
        }
        QImage mask(size, QImage::Format_Grayscale8);
        if (mask.isNull())
            throw std::bad_alloc();
        for (int y = 0; y < size.height(); ++y) {
            const double fy = qBound(0.0, (y + 0.5) * maskSize / size.height() - 0.5, double(maskSize - 1));
            const int y0 = int(fy), y1 = qMin(y0 + 1, maskSize - 1);
            auto *row = mask.scanLine(y);
            for (int x = 0; x < size.width(); ++x) {
                const double fx = qBound(0.0, (x + 0.5) * maskSize / size.width() - 0.5, double(maskSize - 1));
                const int x0 = int(fx), x1 = qMin(x0 + 1, maskSize - 1);
                const auto interpolate = [&](int line) {
                    const auto *values = logits + line * maskSize;
                    return values[x0] + (values[x1] - values[x0]) * (fx - x0);
                };
                row[x] = interpolate(y0) * (1 - (fy - y0)) + interpolate(y1) * (fy - y0) > 0 ? 255 : 0;
            }
        }
        return traceMask(mask, original);
    }

    const std::array<const char *, 3> featureNames_{"image_embed", "high_res_0", "high_res_1"};
    Ort::Env env_{ORT_LOGGING_LEVEL_WARNING, "AIDA"};
    Ort::MemoryInfo memory_ = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Session encoder_{nullptr};
    Ort::Session decoder_{nullptr};
    std::vector<Ort::Value> features_;
    qint64 imageKey_ = 0;
};
}
#endif

QString segmentationModelDirectory()
{
    const auto configured = qEnvironmentVariable("AIDA_SEGMENTATION_MODEL_DIR");
    return configured.isEmpty() ? QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("models/sam2.1-tiny"))
                                : configured;
}

SegmentationResult segmentInstance(const QImage &image, const QRectF &bounds, const QString &directory)
{
#ifdef AIDA_ONNXRUNTIME
    const QDir models(directory);
    if (!QFileInfo(models.filePath(QStringLiteral("encoder.onnx"))).isFile()
        || !QFileInfo(models.filePath(QStringLiteral("decoder.onnx"))).isFile()) {
        return {{}, L::tr("Segmentation model missing in %1. Use Draw Contour to continue.").arg(directory)};
    }
    try {
        static std::mutex mutex;
        static QString loadedDirectory;
        static std::unique_ptr<Sam> model;
        const std::lock_guard guard(mutex);
        if (!model || loadedDirectory != directory) {
            model = std::make_unique<Sam>(directory);
            loadedDirectory = directory;
        }
        auto rings = model->run(image, bounds);
        if (!rings.isEmpty() && validContour(rings, image.size()))
            return {std::move(rings), {}};
        return {{}, L::tr("No usable contour was returned. Use Draw Contour to continue.")};
    } catch (const std::exception &error) {
        return {{}, L::tr("Segmentation failed. Use Draw Contour to continue. %1").arg(QString::fromUtf8(error.what()))};
    }
#else
    Q_UNUSED(image);
    Q_UNUSED(bounds);
    Q_UNUSED(directory);
    return {{}, L::tr("This build has no ONNX Runtime. Use Draw Contour to continue.")};
#endif
}
