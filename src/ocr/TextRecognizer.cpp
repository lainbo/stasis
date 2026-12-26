#include "ocr/TextRecognizer.h"

#include <QImage>
#include <QList>
#include <QPainter>
#include <QRect>
#include <QResource>
#include <QScopeGuard>
#include <QStringList>
#include <QThreadPool>
#include <QtConcurrentMap>

#include <onnxruntime_cxx_api.h>

#include <algorithm>
#include <array>
#include <vector>

// 用 PaddleOCR 的 PP-OCRv6 small 模型：先用检测模型找出每行文字的位置，再用识别模型逐行识别。
// medium 模型识别屏幕截图没有更准，却要三倍以上的时间。macOS 自带的识别会漏掉并排的整栏文字，长图里大部分认不出。
// 图片的处理方法和下面的参数来自模型自带的 inference.yml，以及 PaddleX 里对应的实现。

namespace stasis::ocr {

namespace {

// 检测模型的输入，宽和高都要是它的倍数。
constexpr int kStride = 32;
// 像素属于文字的概率超过这个值，就算作文字。
constexpr float kPixelThreshold = 0.2F;
// 一块文字的平均概率低于这个值时，不是文字。
constexpr float kBoxThreshold = 0.45F;
// 检测模型标出的范围比文字小一圈，按这个比例放大。
constexpr double kUnclipRatio = 1.4;
// 比这更窄的范围是噪点。
constexpr int kMinBoxSize = 3;
// 识别模型的输入高度固定，宽度按比例缩放。
constexpr int kLineHeight = 48;
// 紧贴图片边缘的文字检测不到，检测之前在四周加一圈空白。
constexpr int kMargin = 32;
// 检测占用的内存和图片大小成正比，太长或太宽时分段检测。这两个值都是 kStride 的倍数。
// 相邻两段重叠一部分，切口上的文字在其中一段里是完整的。
constexpr int kPartSize = 1920;
constexpr int kPartOverlap = 256;

// 颜色归一化的参数，依次是蓝、绿、红。
struct Normalization {
    std::array<float, 3> mean;
    std::array<float, 3> deviation;
};
constexpr Normalization kDetection{{0.485F, 0.456F, 0.406F}, {0.229F, 0.224F, 0.225F}};
constexpr Normalization kRecognition{{0.5F, 0.5F, 0.5F}, {0.5F, 0.5F, 0.5F}};

Ort::Session openModel(const Ort::Env &env, const QString &path, const Ort::SessionOptions &options)
{
    const QResource model(path);
    return {env, model.data(), size_t(model.size()), options};
}

// 识别模型的输出依次对应的字符。
QStringList loadCharacters()
{
    // 每行一个字符，形如“  - 字”，有特殊含义的字符写在单引号里。
    const QString config = QString::fromUtf8(QResource(QStringLiteral("/models/recognition.yml")).uncompressedData());
    const QString header = QStringLiteral("character_dict:\n");
    // 第一个输出表示没有字符。
    QStringList characters{QString()};
    for (const QString &line : config.sliced(config.indexOf(header) + header.size()).split(u'\n', Qt::SkipEmptyParts)) {
        const QString value = line.sliced(4);
        characters.append(value.startsWith(u'\'')
                              ? value.sliced(1, value.size() - 2).replace(QStringLiteral("''"), QStringLiteral("'"))
                              : value);
    }
    characters.append(QStringLiteral(" "));
    return characters;
}

// image 的格式是 RGB32。
Ort::Value run(Ort::Session &session, const QImage &image, const Normalization &normalization)
{
    const size_t pixels = size_t(image.width()) * image.height();
    std::vector<float> input(pixels * 3);
    for (int channel = 0; channel < 3; ++channel) {
        auto output = input.begin() + qsizetype(pixels) * channel;
        for (int y = 0; y < image.height(); ++y) {
            const uchar *line = image.constScanLine(y) + channel;
            for (int x = 0; x < image.width(); ++x)
                *output++ = (line[x * 4] / 255.F - normalization.mean[channel]) / normalization.deviation[channel];
        }
    }
    const std::array<int64_t, 4> shape{1, 3, image.height(), image.width()};
    const Ort::Value tensor = Ort::Value::CreateTensor(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault),
                                                       input.data(), input.size(), shape.data(), shape.size());
    const Ort::AllocatorWithDefaultOptions allocator;
    const auto inputName = session.GetInputNameAllocated(0, allocator);
    const auto outputName = session.GetOutputNameAllocated(0, allocator);
    const char *inputNames[]{inputName.get()};
    const char *outputNames[]{outputName.get()};
    return std::move(session.Run(Ort::RunOptions(), inputNames, &tensor, 1, outputNames, 1).front());
}

// 返回 image 里每个像素属于文字的概率。一行文字可能比一段还宽，所以左右分段时先拼好概率，再找文字的范围。
std::vector<float> detectPixels(Ort::Session &session, const QImage &image)
{
    std::vector<float> probabilities(size_t(image.width()) * image.height());
    for (int left = 0, right = 0; right < image.width(); left += kPartSize - kPartOverlap) {
        right = std::min(left + kPartSize, image.width());
        const Ort::Value output = run(session, image.copy(left, 0, right - left, image.height()), kDetection);
        // 重叠的部分，左半用上一段的，右半用这一段的。
        const int skipped = left > 0 ? kPartOverlap / 2 : 0;
        const float *line = output.GetTensorData<float>();
        for (int y = 0; y < image.height(); ++y, line += right - left)
            std::copy(line + skipped, line + right - left,
                      probabilities.begin() + qsizetype(y) * image.width() + left + skipped);
    }
    return probabilities;
}

// 找出相连的文字像素，返回每一块的范围。probabilities 来自 detectPixels()。
QList<QRect> findBoxes(const std::vector<float> &probabilities, const QSize &size)
{
    const QRect bounds(QPoint(), size);
    std::vector<bool> visited(size_t(size.width()) * size.height());
    std::vector<QPoint> pending;
    const auto visit = [&](const QPoint &pixel) {
        const size_t index = size_t(pixel.y()) * size.width() + pixel.x();
        if (!bounds.contains(pixel) || visited[index] || probabilities[index] <= kPixelThreshold)
            return;
        visited[index] = true;
        pending.push_back(pixel);
    };

    QList<QRect> boxes;
    for (int y = 0; y < size.height(); ++y) {
        for (int x = 0; x < size.width(); ++x) {
            visit({x, y});
            QRect box;
            float sum = 0;
            int count = 0;
            while (!pending.empty()) {
                const QPoint pixel = pending.back();
                pending.pop_back();
                box |= QRect(pixel, QSize(1, 1));
                sum += probabilities[size_t(pixel.y()) * size.width() + pixel.x()];
                ++count;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx)
                        visit(pixel + QPoint(dx, dy));
                }
            }
            if (std::min(box.width(), box.height()) < kMinBoxSize || sum < kBoxThreshold * float(count))
                continue;
            const int margin = qRound(kUnclipRatio * box.width() * box.height() / (2 * (box.width() + box.height())));
            boxes.append(box.adjusted(-margin, -margin, margin, margin));
        }
    }
    return boxes;
}

// 找出每段文字的位置，单位是 image 的像素。
QList<Segment> detectSegments(Ort::Session &session, const QImage &image)
{
    const auto padded = [](int length) { return (length + 2 * kMargin + kStride - 1) / kStride * kStride; };
    QImage canvas(padded(image.width()), padded(image.height()), QImage::Format_RGB32);
    // 左上角通常是背景。用别的颜色时，空白的边缘可能被当成文字。
    canvas.fill(image.pixel(0, 0));
    QPainter(&canvas).drawImage(QRect({kMargin, kMargin}, image.size()), image);

    QList<Segment> segments;
    for (int top = 0, bottom = 0; bottom < canvas.height(); top += kPartSize - kPartOverlap) {
        bottom = std::min(top + kPartSize, canvas.height());
        const QImage part = canvas.copy(0, top, canvas.width(), bottom - top);
        // 重叠的部分，上半归上一段，下半归下一段。
        const int from = top > 0 ? top + kPartOverlap / 2 : 0;
        const int to = bottom < canvas.height() ? bottom - kPartOverlap / 2 : bottom;
        for (const QRect &found : findBoxes(detectPixels(session, part), part.size())) {
            const int center = found.center().y() + top;
            const QRect box = found.translated(-kMargin, top - kMargin) & image.rect();
            // 完全落在四周空白里的是误报。
            if (center >= from && center < to && !box.isEmpty())
                segments.append({box, {}, {}});
        }
    }
    return segments;
}

// 识别 image 里 segment.box 处的文字，写进 segment。
void recognizeSegment(Ort::Session &session, const QImage &image, Segment &segment, const QStringList &characters)
{
    const QSize size = segment.box.size();
    const QImage input = image.copy(segment.box)
                             .scaled(std::max(1, size.width() * kLineHeight / size.height()), kLineHeight,
                                     Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const Ort::Value output = run(session, input, kRecognition);
    // 从左到右每个位置上各个字符的概率。同一个字占几个连续的位置，只算一次。
    const float *scores = output.GetTensorData<float>();
    const int64_t positions = output.GetTensorTypeAndShapeInfo().GetShape()[1];
    qsizetype last = 0;
    int count = 0;
    for (int64_t i = 0; i < positions; ++i, scores += characters.size()) {
        const qsizetype best = std::max_element(scores, scores + characters.size()) - scores;
        if (best != last) {
            segment.text += characters[best];
            // 少数汉字在 QString 里占两个字符，中心是同一处。
            segment.centers.resize(segment.text.size(), int((2 * i + 1) * size.width() / (2 * positions)));
            segment.confidence += scores[best];
            ++count;
        }
        last = best;
    }
    segment.confidence /= float(std::max(count, 1));
}

QString joinSegments(QList<Segment> segments)
{
    std::ranges::sort(segments, {}, [](const Segment &segment) { return segment.box.center().y(); });
    QStringList rows;
    for (auto row = segments.begin(); row != segments.end();) {
        const auto next = std::find_if(row, segments.end(), [bottom = row->box.bottom()](const Segment &segment) {
            return segment.box.center().y() > bottom;
        });
        std::sort(row, next, [](const Segment &a, const Segment &b) { return a.box.x() < b.box.x(); });
        QStringList texts;
        for (; row != next; ++row)
            texts.append(row->text.trimmed());
        rows.append(texts.join(u' '));
    }
    return rows.join(u'\n');
}

} // namespace

QRect Segment::rangeBox(qsizetype from, qsizetype to) const
{
    // 相邻两个字的分界在它们中心的正中间。
    const int left = from > 0 ? (centers[from - 1] + centers[from]) / 2 : 0;
    const int right = to < centers.size() ? (centers[to - 1] + centers[to]) / 2 : box.width();
    return {box.x() + left, box.y(), right - left, box.height()};
}

QList<Segment> recognizeSegments(const QImage &image)
{
    QImage source = image.convertToFormat(QImage::Format_RGB32);
    // 后面都按图片自己的像素计算。Retina 截图也不缩小，缩小一半时，终端里成列的小字识别率从 97% 降到 85%。
    source.setDevicePixelRatio(1);
    // Windows 的官方版本默认把使用数据发给微软。创建 Env 时就会发送，要在那之前关掉。这个函数不使用参数。
    Ort::ThrowOnError(Ort::GetApi().DisableTelemetryEvents(nullptr));
    // 每次识别都重新加载模型，只要 35 毫秒，用完就释放识别时占用的几百 MB 内存。
    const Ort::Env env;
    Ort::Session detection = openModel(env, QStringLiteral("/models/detection.onnx"), Ort::SessionOptions());
    QList<Segment> segments = detectSegments(detection, source);

    // 几段同时识别，每段只用一个线程，比一段用全部线程快。
    Ort::SessionOptions options;
    options.SetIntraOpNumThreads(1);
    Ort::Session recognition = openModel(env, QStringLiteral("/models/recognition.onnx"), options);
    const QStringList characters = loadCharacters();
    // 等的时候让出一个线程。后台的线程少，又有几次识别同时进行时，才不会互相等。
    QThreadPool *pool = QThreadPool::globalInstance();
    pool->releaseThread();
    const auto reserve = qScopeGuard([pool] { pool->reserveThread(); });
    QtConcurrent::blockingMap(segments,
                              [&](Segment &segment) { recognizeSegment(recognition, source, segment, characters); });
    segments.removeIf([](const Segment &segment) { return segment.text.trimmed().isEmpty(); });
    return segments;
}

QString recognizeText(const QImage &image)
{
    return joinSegments(recognizeSegments(image));
}

} // namespace stasis::ocr
