#include "capture/ScreenshotArchive.h"

#include "config/Setting.h"
#include "output/ImageOutput.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QtConcurrentRun>

#include <chrono>

namespace stasis {

using namespace std::chrono_literals;

namespace {

const config::Setting<bool> kEnabled("archive/enabled");
const config::Setting<int>
    kDays("archive/days", {.isValid = [](int days) { return days >= 1 && days <= ScreenshotArchive::kMaxDays; }});
const config::Setting<int>
    kLimit("archive/limit", {.isValid = [](int limit) { return limit >= 1 && limit <= ScreenshotArchive::kMaxLimit; }});
constexpr int kDefaultDays = 7;
constexpr int kDefaultLimit = 100;
// 缩略图最多多少像素，是横条里一张图的两倍，Retina 屏幕上也清楚。
constexpr QSize kThumbnailSize(420, 300);
// 长边超过短边这么多倍的图片，整张缩小后只剩一条线，缩略图只留开头的一段。
constexpr int kMaxRatio = 2;

QImage createThumbnail(const QImage &image)
{
    const QSize size = image.size();
    const QImage start = image.copy(QRect(QPoint(), size.boundedTo(size.transposed() * kMaxRatio)));
    return start.scaled(start.size().boundedTo(kThumbnailSize), Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

// directory 里存着哪些截图，从新到旧。用户自己放进来的文件不算。
QList<qint64> timesIn(const QString &directory)
{
    QList<qint64> times;
    const QStringList names =
        QDir(directory).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name | QDir::Reversed);
    for (const QString &name : names) {
        if (const qint64 time = name.section(u'.', 0, 0).toLongLong())
            times.append(time);
    }
    return times;
}

} // namespace

ScreenshotArchive::ScreenshotArchive(const QString &directory)
    : m_directory(directory)
    , m_thumbnails(QDir(directory).filePath(QStringLiteral("thumbnails")))
{
    prune();
    // Stasis 一直开着，不截图时也按时删除过期的。
    m_pruneTimer.callOnTimeout(this, &ScreenshotArchive::prune);
    m_pruneTimer.start(1h);
}

QString ScreenshotArchive::imagePath(qint64 time) const
{
    return QStringLiteral("%1/%2.png").arg(m_directory).arg(time);
}

QString ScreenshotArchive::thumbnailPath(qint64 time) const
{
    return QStringLiteral("%1/%2.png").arg(m_thumbnails).arg(time);
}

QList<ScreenshotArchive::Entry> ScreenshotArchive::entries() const
{
    QList<Entry> entries;
    // 缩略图最后才写，有它就说明图片已经写完。
    for (const qint64 time : timesIn(m_thumbnails)) {
        // 只读文件开头写着的大小，不解码。
        if (const QSize size = QImageReader(imagePath(time)).size(); size.isValid())
            entries.append({time, size});
    }
    return entries;
}

QImage ScreenshotArchive::image(qint64 time) const
{
    // Qt 默认不读展开后超过 256 MB 的图片，长截图可能比它大。
    const int limit = QImageReader::allocationLimit();
    QImageReader::setAllocationLimit(0);
    const QImage image = output::readImage(imagePath(time));
    QImageReader::setAllocationLimit(limit);
    return image;
}

QImage ScreenshotArchive::thumbnail(qint64 time) const
{
    return output::readImage(thumbnailPath(time));
}

void ScreenshotArchive::add(const QImage &image)
{
    if (!isEnabled())
        return;
    const qint64 time = QDateTime::currentMSecsSinceEpoch();
    QDir().mkpath(m_thumbnails);
    QtConcurrent::run([image, path = imagePath(time), thumbnail = thumbnailPath(time)] {
        return output::writePng(image, path) && output::writePng(createThumbnail(image), thumbnail);
    }).then(this, [this, time](bool isWritten) {
        // 磁盘满了时可能只写了一半。
        if (!isWritten)
            removeFiles(time);
        prune();
    });
}

void ScreenshotArchive::remove(qint64 time)
{
    removeFiles(time);
    emit changed();
}

void ScreenshotArchive::removeFiles(qint64 time) const
{
    QFile::remove(imagePath(time));
    QFile::remove(thumbnailPath(time));
}

void ScreenshotArchive::clear()
{
    for (const qint64 time : timesIn(m_directory))
        removeFiles(time);
    prune();
}

void ScreenshotArchive::prune()
{
    const qint64 oldest = QDateTime::currentDateTime().addDays(-days()).toMSecsSinceEpoch();
    const int limit = this->limit();
    const QList<qint64> times = timesIn(m_directory);
    for (qsizetype i = 0; i < times.size(); ++i) {
        if (i >= limit || times[i] < oldest)
            removeFiles(times[i]);
    }
    // 用户自己删掉了图片，留下的缩略图也删掉。
    for (const qint64 time : timesIn(m_thumbnails)) {
        if (!QFile::exists(imagePath(time)))
            removeFiles(time);
    }
    emit changed();
}

bool ScreenshotArchive::isEnabled() const
{
    return kEnabled.saved().value_or(true);
}

void ScreenshotArchive::setEnabled(bool enabled)
{
    kEnabled.save(enabled);
    emit changed();
}

int ScreenshotArchive::days() const
{
    return kDays.saved().value_or(kDefaultDays);
}

void ScreenshotArchive::setDays(int days)
{
    kDays.save(days);
    prune();
}

int ScreenshotArchive::limit() const
{
    return kLimit.saved().value_or(kDefaultLimit);
}

void ScreenshotArchive::setLimit(int limit)
{
    kLimit.save(limit);
    prune();
}

} // namespace stasis
