#include "capture/CopiedScreenshot.h"

#include "capture/PinnedImage.h"
#include "output/ImageOutput.h"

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

Copied copied;

} // namespace

void copyScreenshot(const QImage &image, const QRect &place, PinnedImage *pin)
{
    output::copyImage(image);
    copied = {image, place, pin};
}

bool hasCopiedScreenshot()
{
    return !copied.image.isNull();
}

void pinCopiedScreenshot()
{
    if (copied.pin) {
        copied.pin->raise();
        return;
    }
    // 原来的屏幕可能已经断开。
    const QScreen *screen = QGuiApplication::screenAt(copied.place.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    copied.pin = new PinnedImage(copied.image, copied.place.topLeft(), screen->geometry());
    copied.pin->showPinned();
}

} // namespace stasis
