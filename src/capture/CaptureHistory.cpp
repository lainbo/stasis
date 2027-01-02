#include "capture/CaptureHistory.h"

#include "config/Setting.h"

#include <QColorSpace>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QUuid>

#include <algorithm>
#include <memory>
#include <utility>

namespace stasis {

namespace {

const config::Setting<int>
    kLimit("history/limit", {.isValid = [](int limit) { return limit >= 1 && limit <= CaptureHistory::kMaxLimit; }});
constexpr int kDefaultLimit = 3;
// 临时文件夹里的文件名以它开头。
const QString kFilePrefix = QStringLiteral("Stasis-history-");

// 一张图片的像素，用到时系统才从文件里读进来，不算在程序占用的内存里。
struct StoredPixels {
    ~StoredPixels()
    {
        // Windows 上还在使用的文件删不掉。
        file.unmap(data);
        file.remove();
    }

    QFile file{QDir::temp().filePath(kFilePrefix + QUuid::createUuid().toString(QUuid::Id128))};
    uchar *data = nullptr;
};

// 返回像素存在磁盘上的 image。磁盘放不下时返回 image 自己，仍然放在内存里。
QImage moveToDisk(const QImage &image)
{
    auto pixels = std::make_unique<StoredPixels>();
    QFile &file = pixels->file;
    const bool isOpen = file.open(QFile::ReadWrite | QFile::NewOnly | QFile::Unbuffered);
#ifdef Q_OS_MACOS
    // 看到屏幕上的内容要有录屏权限。写之前就删掉文件名，其他程序打不开它，Stasis 不管怎样退出，系统都会收回空间。
    QFile::remove(file.fileName());
#endif
    const qint64 size = image.sizeInBytes();
    if (!isOpen || file.write(reinterpret_cast<const char *>(image.constBits()), size) != size
        || !(pixels->data = file.map(0, size)))
        return image;
    // 关上以后仍然可以读。一直开着的话，记住很多张长截图时会超过系统允许的个数。
    file.close();
    const uchar *data = pixels->data;
    QImage copy(
        data, image.width(), image.height(), image.bytesPerLine(), image.format(),
        [](void *info) { delete static_cast<StoredPixels *>(info); }, pixels.release());
    copy.setDevicePixelRatio(image.devicePixelRatio());
    copy.setColorSpace(image.colorSpace());
    return copy;
}

} // namespace

#ifdef Q_OS_WIN
CaptureHistory::CaptureHistory()
{
    QDir directory = QDir::temp();
    for (const QString &name : directory.entryList({kFilePrefix + u'*'}))
        directory.remove(name);
}
#endif

int CaptureHistory::limit() const
{
    return kLimit.saved().value_or(kDefaultLimit);
}

void CaptureHistory::setLimit(int limit)
{
    kLimit.save(limit);
    trim();
}

void CaptureHistory::add(CaptureMoment moment)
{
    // 窗口之后可能移走或者关闭，不能再问程序里面有哪些元素。
    for (platform::ScreenWindow &window : moment.windows)
        window.processId = 0;
    // 几块屏幕的马赛克用到同样的画面，只存一份。
    QHash<qint64, QImage> copies;
    const auto store = [&](QImage &image) {
        if (m_stored.contains(image.cacheKey()))
            return;
        QImage &copy = copies[image.cacheKey()];
        if (copy.isNull()) {
            copy = moveToDisk(image);
            m_stored.insert(copy.cacheKey());
        }
        image = copy;
    };
    for (CaptureOverlay::Content &content : moment.screens) {
        store(content.image);
        content.textures->replaceImages(store);
        if (std::optional<CaptureOverlay::LongView> &longView = content.longView) {
            store(longView->screen);
            const auto stitcher = std::make_shared<ScrollStitcher>(*longView->stitcher);
            stitcher->replaceImages(store);
            longView->stitcher = stitcher;
        }
    }
    m_moments.append(std::move(moment));
    trim();
}

void CaptureHistory::trim()
{
    m_moments.remove(0, std::max<qsizetype>(m_moments.size() - limit(), 0));
}

QList<CaptureMoment> CaptureHistory::momentsOn(const QList<platform::ScreenFrame> &frames) const
{
    QList<CaptureMoment> moments;
    for (CaptureMoment moment : m_moments) {
        const auto isMissing = [&frames](const CaptureOverlay::Content &content) {
            return content.covered
                && std::ranges::none_of(
                       frames, [&](const QRect &screen) { return screen == content.geometry; },
                       &platform::ScreenFrame::geometry);
        };
        if (std::ranges::any_of(moment.screens, isMissing))
            continue;
        QList<CaptureOverlay::Content> screens;
        for (const platform::ScreenFrame &frame : frames) {
            const auto content = std::ranges::find(moment.screens, frame.geometry, &CaptureOverlay::Content::geometry);
            if (content != moment.screens.end())
                screens.append(*content);
            else
                // 画面在 CaptureOverlay::updateTextures() 里交给它。
                screens.append({frame.geometry, frame.image,
                                std::make_shared<annotation::MosaicTextures>(QList<annotation::Picture>())});
        }
        moment.screens = screens;
        moments.append(moment);
    }
    return moments;
}

} // namespace stasis
