#include "capture/CopiedScreenshot.h"

#include "capture/PinnedImage.h"
#include "output/ImageOutput.h"
#include "platform/ScreenCapture.h"

#include <QColorSpace>
#include <QCursor>
#include <QGuiApplication>
#include <QImage>
#include <QPointer>
#include <QRect>
#include <QScreen>

namespace stasis {

namespace {

struct Copied {
    QImage image;
    QRect place;
    // 正显示着它的贴图，没有时为空。
    QPointer<PinnedImage> pin;
};

// 上次复制的截图。
Copied screenshot;
// 上次固定的其他程序的图片，用来判断剪贴板里的是不是同一张。没有原来的位置，place 为空。
Copied outside;

QScreen *screenAt(const QPoint &pos)
{
    QScreen *screen = QGuiApplication::screenAt(pos);
    return screen ? screen : QGuiApplication::primaryScreen();
}

// 变成和 screen 的截图一样的图片：32 位像素，用屏幕的色彩空间，一个像素对应一个物理像素。标注和显示都按这样的图片处理。
QImage likeScreenshot(QImage image, QScreen *screen)
{
    if (!image.colorSpace().isValid())
        image.setColorSpace(QColorSpace::SRgb);
    // Qt 6.12 一步同时转换色彩空间和格式时，半透明的像素颜色不对，要分成两步。
    image = image.convertedToColorSpace(platform::screenColorSpace(screen));
    image = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    image.setDevicePixelRatio(screen->devicePixelRatio());
    return image;
}

PinnedImage *createPin(const Copied &copied)
{
    if (!copied.place.isNull()) {
        // 原来的屏幕可能已经断开。
        const QRect screen = screenAt(copied.place.center())->geometry();
        return new PinnedImage(copied.image, copied.place.topLeft(), screen);
    }
    const QPoint mouse = QCursor::pos();
    QScreen *screen = screenAt(mouse);
    const QImage image = likeScreenshot(copied.image, screen);
    // 比屏幕大时，贴图会缩小到放得下。
    const QSizeF size = image.deviceIndependentSize();
    const QSizeF shown = size.scaled(size.boundedTo(screen->size()), Qt::KeepAspectRatio);
    const QPointF topLeft = mouse - QPointF(shown.width(), shown.height()) / 2;
    return new PinnedImage(image, topLeft.toPoint(), screen->geometry());
}

} // namespace

void copyScreenshot(const QImage &image, const QRect &place, PinnedImage *pin)
{
    output::copyImage(image);
    screenshot = {image, place, pin};
}

bool pinCopiedImage()
{
    // 剪贴板里可能就是上次复制的截图。
    const QImage image = output::copiedImage();
    const bool isOutside = !image.isNull() && image != screenshot.image;
    if (isOutside && image != outside.image)
        outside = {image, {}, nullptr};
    Copied &copied = isOutside ? outside : screenshot;
    if (copied.image.isNull())
        return false;
    if (copied.pin) {
        copied.pin->raise();
        return true;
    }
    copied.pin = createPin(copied);
    copied.pin->showPinned();
    return true;
}

} // namespace stasis
