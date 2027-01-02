#include "output/ImageOutput.h"

#include "config/Setting.h"
#include "output/AvifEncoder.h"
#include "output/SaveDialog.h"
#include "output/WebpEncoder.h"
#include "platform/Translation.h"
#include "platform/Windowing.h"

#include <QBuffer>
#include <QClipboard>
#include <QColorSpace>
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
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrentRun>

#include <algorithm>
#include <limits>

namespace stasis::output {

namespace {

const config::Setting<QString> kFormat("output/imageFormat", {.isValid = [](const QString &suffix) {
                                           return std::ranges::find(imageFormats(), suffix, &ImageFormat::suffix)
                                               != imageFormats().end();
                                       }});
const config::Setting<bool> kDirect("output/savesDirectly");
const config::Setting<bool> kCopies("output/savesCopies");
const config::Setting<QString> kDirectory("output/imageDirectory",
                                          {.isUsableHere = config::isFolderHere, .isPerSystem = true});
constexpr int kUnlimited = std::numeric_limits<int>::max();
#ifdef Q_OS_WIN
constexpr int kAvifMaxSide = kAvifMaxCell.height();
#else
constexpr int kAvifMaxSide = kUnlimited;
#endif

using platform::tr;

// 交给后台写入的图片。
struct SavingImage {
    QImage image;
    ImageKind kind;
    QString path;
    ImageFormat format;
};

// 后台没能写入的。
QList<SavingImage> unsavedImages;
bool isCapturing = false;
bool isAsking = false;

QString filterOf(const ImageFormat &format)
{
    return tr("save.filter").arg(format.name, format.suffix);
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
QString newImageName(ImageKind kind)
{
    const QString name = kind == ImageKind::Screenshot ? tr("save.screenshot.name") : tr("save.collage.name");
    return name.arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss")));
}

// 没能写进 path，提示原因。
void showFailure(ImageKind kind, const QString &path)
{
    showSaveError(kind == ImageKind::Screenshot ? tr("save.screenshot.failed") : tr("save.collage.failed"), path);
}

// 图片要先编码好，再交给这里一次写完，编码期间文件夹里没有残缺的图片。
bool writeData(const QByteArray &data, const QString &path)
{
    QFile file(path);
    return !data.isEmpty() && file.open(QFile::WriteOnly) && file.write(data) == data.size() && file.flush();
}

bool writeImage(const QImage &image, const QString &path, const ImageFormat &format)
{
    // Qt 没有写 AVIF 的插件。
    if (format.suffix == QStringLiteral("avif"))
        return writeData(encodedAvif(image), path);
    // Qt 写 WebP 时不能选压缩得多仔细，照片多的大图片要好几秒。
    if (format.suffix == QStringLiteral("webp"))
        return writeData(encodedWebp(image), path);
    QByteArray data;
    QBuffer buffer(&data);
    QImageWriter writer(&buffer, format.suffix.toLatin1());
    writer.setQuality(format.quality);
    return writer.write(image) && writeData(data, path);
}

// 能不能写入 path。已有的文件不变，没有这个文件时也不留下空的。
bool canWrite(const QString &path)
{
    QFile file(path);
    const bool isNew = !file.exists();
    if (!file.open(QFile::Append))
        return false;
    if (isNew)
        file.remove();
    return true;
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

void askAboutUnsaved();

// 在后台运行 write，它返回有没有写成。没能写入时让用户另选位置。
void saveInBackground(const SavingImage &saving, bool (*write)(const QImage &, const QString &, const ImageFormat &))
{
    QtConcurrent::run(write, saving.image, saving.path, saving.format).then(qApp, [saving](bool saved) {
        if (saved)
            return;
        unsavedImages.append(saving);
        askAboutUnsaved();
    });
}

// 弹出保存对话框，先填好文件名 name，选中 format，再按用户选的在后台保存。选的位置不能写入时提示原因，
// 让用户另选，直到选好或者取消。返回有没有选好。
bool saveWithDialog(const QImage &image, ImageKind kind, const QString &name, const ImageFormat *format)
{
    QStringList filters;
    for (const ImageFormat &option : imageFormats()) {
        if (canHold(option, image))
            filters.append(filterOf(option));
    }
    const QString title = kind == ImageKind::Screenshot ? tr("save.screenshot") : tr("save.collage");
    while (true) {
        QString filter = filterOf(*format);
        const QString chosen = askSavePath(title, QStringLiteral("%1.%2").arg(name, format->suffix),
                                           filters.join(QStringLiteral(";;")), &filter);
        if (chosen.isEmpty())
            return false;
        format = &*std::ranges::find(imageFormats(), filter, filterOf);
        const QString path = withUsualSuffix(chosen);
        if (canWrite(path)) {
            saveInBackground({image, kind, path, *format}, writeImage);
            return true;
        }
        showFailure(kind, path);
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
        const SavingImage unsaved = unsavedImages.takeFirst();
        showFailure(unsaved.kind, unsaved.path);
        saveWithDialog(unsaved.image, unsaved.kind, QFileInfo(unsaved.path).completeBaseName(), &unsaved.format);
    }
    platform::restorePreviousApp();
    isAsking = false;
}

void saveDirectly(const QImage &image, ImageKind kind)
{
    const ImageFormat &format = formatFor(image);
    const QString path =
        QDir(imageDirectory()).filePath(QStringLiteral("%1.%2").arg(newImageName(kind), format.suffix));
    saveInBackground({image, kind, path, format}, writeNewImage);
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
    return data ? imageIn(*data) : QImage();
}

QImage readImage(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    return reader.read();
}

bool writePng(const QImage &image, const QString &path)
{
    return writeImage(image, path, imageFormats().first());
}

QImage toScreenshotPixels(QImage image, const QColorSpace &space)
{
    if (!image.colorSpace().isValid())
        image.setColorSpace(QColorSpace::SRgb);
    // Qt 6.12 一步同时转换色彩空间和格式时，半透明的像素颜色不对，要分成两步。
    image = image.convertedToColorSpace(space);
    return image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
}

QImage imageIn(const QMimeData &data)
{
    const QList<QUrl> urls = data.urls();
    // 从网页复制图片时可能带着网址，复制文件时剪贴板里的图片是文件的图标。
    if (std::ranges::none_of(urls, &QUrl::isLocalFile)) {
#ifdef Q_OS_WIN
        // Chrome 同时放 PNG 和位图。位图里半透明的颜色已经乘过透明度，Qt 优先读位图，会再乘一次，颜色变暗。
        const QByteArray png = data.data(QStringLiteral("application/x-qt-windows-mime;value=\"PNG\""));
        if (const QImage image = QImage::fromData(png, "PNG"); !image.isNull())
            return image;
#endif
        return qvariant_cast<QImage>(data.imageData());
    }
    for (const QUrl &url : urls) {
        if (const QImage image = readImage(url.toLocalFile()); !image.isNull())
            return image;
    }
    // 微信复制图片时，同时放图片和它自己文件夹里的文件，macOS 不让其他程序读这个文件，这时用图片。
    const bool isDenied = std::ranges::any_of(urls, [](const QUrl &url) {
        const QFileInfo file(url.toLocalFile());
        return file.exists() && !file.isReadable();
    });
    return isDenied ? qvariant_cast<QImage>(data.imageData()) : QImage();
}

const QList<ImageFormat> &imageFormats()
{
    static const QList<ImageFormat> formats{
        // 只影响压缩得多紧，画面都没有损失。照片多的图片比默认值快 5 倍，文件大一成。
        {QStringLiteral("png"), QStringLiteral("PNG"), QT_TR_NOOP("settings.screenshots.format.png"), kUnlimited, 75},
        // 用无损压缩。文字多的截图用有损压缩，文件反而更大。
        {QStringLiteral("webp"), QStringLiteral("WebP"), QT_TR_NOOP("settings.screenshots.format.webp"), 16383, -1},
        // 高于 90 时才保留全部颜色，否则彩色的文字会发糊。
        {QStringLiteral("jpg"), QStringLiteral("JPG"), QT_TR_NOOP("settings.screenshots.format.jpg"), 65500, 92},
        {QStringLiteral("avif"), QStringLiteral("AVIF"), QT_TR_NOOP("settings.screenshots.format.avif"), kAvifMaxSide,
         -1},
    };
    return formats;
}

QString defaultImageFormat()
{
    return kFormat.saved().value_or(imageFormats().first().suffix);
}

void setDefaultImageFormat(const QString &suffix)
{
    kFormat.save(suffix);
}

bool savesDirectly()
{
    return kDirect.saved().value_or(false);
}

void setSavesDirectly(bool direct)
{
    kDirect.save(direct);
}

bool savesCopies()
{
    return kCopies.saved().value_or(false);
}

void setSavesCopies(bool saves)
{
    kCopies.save(saves);
}

QString imageDirectory()
{
    return kDirectory.saved().value_or(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
}

void setImageDirectory(const QString &directory)
{
    kDirectory.save(directory);
}

bool saveImage(const QImage &image, ImageKind kind)
{
    if (!savesDirectly())
        return saveWithDialog(image, kind, newImageName(kind), &formatFor(image));
    saveDirectly(image, kind);
    return true;
}

void saveImageFromBackground(const QImage &image)
{
    const bool asks = !savesDirectly();
    if (asks)
        platform::activateApp();
    saveImage(image);
    if (asks)
        platform::restorePreviousApp();
}

void saveCopiedImage(const QImage &image)
{
    if (savesCopies())
        saveDirectly(image, ImageKind::Screenshot);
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
