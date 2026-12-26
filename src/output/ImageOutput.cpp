#include "output/ImageOutput.h"

#include "output/SaveDialog.h"
#include "platform/ImageWriting.h"
#include "platform/Translation.h"
#include "platform/Windowing.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeData>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrentRun>

#include <algorithm>
#include <limits>

namespace stasis::output {

namespace {

constexpr auto kFormatKey = "output/imageFormat";
constexpr auto kDirectKey = "output/savesDirectly";
constexpr auto kCopiesKey = "output/savesCopies";
constexpr auto kDirectoryKey = "output/imageDirectory";
constexpr int kUnlimited = std::numeric_limits<int>::max();
#ifdef Q_OS_WIN
// SVT-AV1 的高最多这么多像素，宽可以到 16384。
constexpr int kAvifMaxSide = 8704;
#else
constexpr int kAvifMaxSide = kUnlimited;
#endif

using platform::tr;

// 后台没能写入的图片。
struct Unsaved {
    QImage image;
    // 原来要写到哪里。
    QString path;
};

QList<Unsaved> unsavedImages;
bool isCapturing = false;
bool isAsking = false;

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

bool canHold(const ImageFormat &format, const QImage &image)
{
    return std::max(image.width(), image.height()) <= format.maxSide;
}

// 默认的格式，它存不下这么大的图片时是第一种。
const ImageFormat &formatFor(const QImage &image)
{
    const auto isDefault = [&image, suffix = defaultImageFormat()](const ImageFormat &format) {
        return format.suffix == suffix && canHold(format, image);
    };
    const auto format = std::ranges::find_if(imageFormats(), isDefault);
    return format != imageFormats().end() ? *format : imageFormats().first();
}

// 新图片的文件名，不带扩展名。
QString newImageName()
{
    return QDateTime::currentDateTime().toString(tr("'截图 'yyyy-MM-dd HH.mm.ss"));
}

bool writeImage(const QImage &image, const QString &path, const ImageFormat &format)
{
    // Qt 没有写 AVIF 的插件。
    if (format.suffix == QStringLiteral("avif"))
        return platform::writeAvif(image, path);
    QFile file(path);
    QImageWriter writer(&file, format.suffix.toLatin1());
    writer.setQuality(format.quality);
    // QImageWriter 不检查最后一段有没有写进去，磁盘满了也可能说写成了。
    return writer.write(image) && file.flush();
}

// 写进 path，已经有同名的文件时在名字后面加数字，返回有没有写成。
bool writeNewImage(const QImage &image, const QString &path, const ImageFormat &format)
{
    const QFileInfo file(path);
    QString target = path;
    // 检查有没有同名的文件和占住这个名字是同一步，同时保存的两张不会写进同一个文件。
    for (int number = 2; !QFile(target).open(QFile::WriteOnly | QFile::NewOnly); ++number) {
        if (!QFile::exists(target))
            return false;
        target = file.dir().filePath(
            QStringLiteral("%1 (%2).%3").arg(file.completeBaseName(), QString::number(number), file.suffix()));
    }
    if (writeImage(image, target, format))
        return true;
    // 可能只写了一半。
    QFile::remove(target);
    return false;
}

// 弹出保存对话框，先填好文件名 name，按用户选的格式保存。没能写入时提示原因，让用户另选位置，直到存好或者取消。
// 返回有没有保存。
bool saveWithDialog(const QImage &image, const QString &name)
{
    QStringList filters;
    for (const ImageFormat &format : imageFormats()) {
        if (canHold(format, image))
            filters.append(filterOf(format));
    }
    const ImageFormat *format = &formatFor(image);
    while (true) {
        QString filter = filterOf(*format);
        const QString chosen = askSavePath(tr("保存截图"), QStringLiteral("%1.%2").arg(name, format->suffix),
                                           filters.join(QStringLiteral(";;")), &filter);
        if (chosen.isEmpty())
            return false;
        format = &*std::ranges::find(imageFormats(), filter, filterOf);
        const QString path = withUsualSuffix(chosen);
        if (writeImage(image, path, *format))
            return true;
        showSaveError(tr("无法保存截图"), path);
    }
}

// 提示后台没能写入的图片，让用户另选位置。
void askAboutUnsaved()
{
    if (isCapturing || isAsking || unsavedImages.isEmpty())
        return;
    isAsking = true;
    platform::activateApp();
    // 对话框开着时，可能又有图片没能写入。
    while (!unsavedImages.isEmpty()) {
        const Unsaved unsaved = unsavedImages.takeFirst();
        showSaveError(tr("无法保存截图"), unsaved.path);
        saveWithDialog(unsaved.image, QFileInfo(unsaved.path).completeBaseName());
    }
    platform::restorePreviousApp();
    isAsking = false;
}

void saveInBackground(const QImage &image)
{
    const ImageFormat &format = formatFor(image);
    const QString path = QDir(imageDirectory()).filePath(QStringLiteral("%1.%2").arg(newImageName(), format.suffix));
    QtConcurrent::run(writeNewImage, image, path, format).then(qApp, [image, path](bool saved) {
        if (saved)
            return;
        unsavedImages.append({image, path});
        askAboutUnsaved();
    });
}

} // namespace

void copyImage(const QImage &image)
{
    QGuiApplication::clipboard()->setImage(image);
}

QImage copiedImage()
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    // 剪贴板清空以后可能没有数据。
    if (!data)
        return {};
    const QList<QUrl> urls = data->urls();
    // 从网页复制图片时可能带着网址，复制文件时剪贴板里的图片是文件的图标。
    if (std::ranges::none_of(urls, &QUrl::isLocalFile)) {
#ifdef Q_OS_WIN
        // Chrome 同时放 PNG 和位图。位图里半透明的颜色已经乘过透明度，Qt 优先读位图，会再乘一次，颜色变暗。
        const QByteArray png = data->data(QStringLiteral("application/x-qt-windows-mime;value=\"PNG\""));
        if (const QImage image = QImage::fromData(png, "PNG"); !image.isNull())
            return image;
#endif
        return qvariant_cast<QImage>(data->imageData());
    }
    for (const QUrl &url : urls) {
        QImageReader reader(url.toLocalFile());
        reader.setAutoTransform(true);
        if (const QImage image = reader.read(); !image.isNull())
            return image;
    }
    // 微信复制图片时，同时放图片和它自己文件夹里的文件，macOS 不让其他程序读这个文件，这时用图片。
    const bool isDenied = std::ranges::any_of(urls, [](const QUrl &url) {
        const QFileInfo file(url.toLocalFile());
        return file.exists() && !file.isReadable();
    });
    return isDenied ? qvariant_cast<QImage>(data->imageData()) : QImage();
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

bool savesDirectly()
{
    return QSettings().value(kDirectKey).toBool();
}

void setSavesDirectly(bool direct)
{
    QSettings().setValue(kDirectKey, direct);
}

bool savesCopies()
{
    return QSettings().value(kCopiesKey).toBool();
}

void setSavesCopies(bool saves)
{
    QSettings().setValue(kCopiesKey, saves);
}

QString imageDirectory()
{
    return QSettings()
        .value(kDirectoryKey, QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
        .toString();
}

void setImageDirectory(const QString &directory)
{
    QSettings().setValue(kDirectoryKey, directory);
}

bool saveImage(const QImage &image)
{
    if (!savesDirectly())
        return saveWithDialog(image, newImageName());
    saveInBackground(image);
    return true;
}

void saveCopiedImage(const QImage &image)
{
    if (savesCopies())
        saveInBackground(image);
}

void setCapturing(bool capturing)
{
    isCapturing = capturing;
    askAboutUnsaved();
}

bool isAskingAboutUnsaved()
{
    return isAsking;
}

} // namespace stasis::output
