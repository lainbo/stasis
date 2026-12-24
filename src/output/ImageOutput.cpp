#include "output/ImageOutput.h"

#include "output/SaveDialog.h"
#include "platform/ImageWriting.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>
#include <QSettings>

#include <algorithm>
#include <limits>

namespace stasis::output {

namespace {

constexpr auto kFormatKey = "output/imageFormat";
constexpr int kUnlimited = std::numeric_limits<int>::max();
#ifdef Q_OS_WIN
// SVT-AV1 的高最多这么多像素，宽可以到 16384。
constexpr int kAvifMaxSide = 8704;
#else
constexpr int kAvifMaxSide = kUnlimited;
#endif

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::output", text);
}

QString filterOf(const ImageFormat &format)
{
    return tr("%1 图片 (*.%2)").arg(format.name, format.suffix);
}

// 在对话框里换成 JPG 时，macOS 加上的扩展名是 jpeg，这里改成 jpg。两个名字里有一个已经存在时不改，
// 因为用户只同意过替换对话框里的那个。
QString withUsualSuffix(const QString &path)
{
    const QFileInfo file(path);
    const QString renamed = file.dir().filePath(file.completeBaseName() + QStringLiteral(".jpg"));
    const bool canRename = file.suffix() == QStringLiteral("jpeg") && !file.exists() && !QFileInfo::exists(renamed);
    return canRename ? renamed : path;
}

bool writeImage(const QImage &image, const QString &path, const ImageFormat &format)
{
    // Qt 没有写 AVIF 的插件。
    if (format.suffix == QStringLiteral("avif"))
        return platform::writeAvif(image, path);
    QImageWriter writer(path, format.suffix.toLatin1());
    writer.setQuality(format.quality);
    return writer.write(image);
}

} // namespace

void copyImage(const QImage &image)
{
    QGuiApplication::clipboard()->setImage(image);
}

const QList<ImageFormat> &imageFormats()
{
    static const QList<ImageFormat> formats{
        {QStringLiteral("png"), QStringLiteral("PNG"), tr("画面没有损失，哪里都能打开"), kUnlimited, -1},
        // 100 表示无损。文字多的截图用有损压缩，文件反而更大。
        {QStringLiteral("webp"), QStringLiteral("WebP"), tr("画面没有损失，文件比 PNG 小"), 16383, 100},
        // 高于 90 时才保留全部颜色，否则彩色的文字会发糊。
        {QStringLiteral("jpg"), QStringLiteral("JPG"), tr("画面稍有损失，哪里都能打开"), 65500, 92},
        {QStringLiteral("avif"), QStringLiteral("AVIF"), tr("画面稍有损失，照片多时文件最小"), kAvifMaxSide, -1},
    };
    return formats;
}

QString defaultImageFormat()
{
    return QSettings().value(kFormatKey, imageFormats().first().suffix).toString();
}

void setDefaultImageFormat(const QString &suffix)
{
    QSettings().setValue(kFormatKey, suffix);
}

bool saveImageWithDialog(const QImage &image)
{
    QStringList filters;
    // 默认的格式存不下这么大的图片时，先选中第一种。
    const ImageFormat *selected = &imageFormats().first();
    for (const ImageFormat &format : imageFormats()) {
        if (std::max(image.width(), image.height()) > format.maxSide)
            continue;
        filters.append(filterOf(format));
        if (format.suffix == defaultImageFormat())
            selected = &format;
    }
    const QString name = QDateTime::currentDateTime().toString(tr("'截图 'yyyy-MM-dd HH.mm.ss"));
    QString filter = filterOf(*selected);
    const QString chosen = askSavePath(tr("保存截图"), QStringLiteral("%1.%2").arg(name, selected->suffix),
                                       filters.join(QStringLiteral(";;")), &filter);
    if (chosen.isEmpty())
        return false;

    const QString path = withUsualSuffix(chosen);
    const bool saved = writeImage(image, path, *std::ranges::find(imageFormats(), filter, filterOf));
    if (!saved)
        showSaveError(tr("无法保存截图"), path);
    return saved;
}

} // namespace stasis::output
