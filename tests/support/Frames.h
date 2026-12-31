#pragma once

// 测试用的画面，和比较图片的函数。

#include "support/Fakes.h"

#include <QColorSpace>
#include <QPainter>
#include <QRandomGenerator>
#include <QScreen>

#include <qrcode/QRWriter.h>

#include <algorithm>

using namespace stasis;

inline constexpr int kScale = 2;
inline constexpr QSize kScreenSize(800, 600);
inline constexpr QRect kSelection(100, 80, 500, 300);

// 2 倍屏上截的图每英寸有多少像素，写在图片里。Word 这类程序按它决定图片显示多大。
#ifdef Q_OS_WIN
inline constexpr int kImageDpi = 192;
#else
inline constexpr int kImageDpi = 144;
#endif

// 两个重叠的窗口，小的在上面。大的有一部分在屏幕外面。
inline constexpr QRect kFrontWindow(300, 200, 300, 200);
inline constexpr QRect kBackWindow(100, 100, 900, 400);
inline const QList<platform::ScreenWindow> kWindows{{kFrontWindow, 11}, {kBackWindow, 22}};
inline constexpr QRect kVisibleBackWindow(100, 100, 700, 400);

// 后面的窗口里的一条帖子，从里到外是正文、帖子和网页内容区。
inline constexpr QRect kPostText(130, 420, 150, 30);
inline constexpr QRect kPost(120, 410, 400, 80);
inline constexpr QRect kPage(110, 120, 600, 5000);
inline const QList<QRect> kPostElements{kPostText, kPost, kPage};
inline constexpr QPoint kInPost(140, 430);

// 和 Retina 屏幕的截图一样：物理像素、2 倍缩放、Display P3。
platform::ScreenFrame makeFrame(const QPoint &origin, const std::function<QRgb(int x, int y)> &pixel);

// 白色画面。正片叠底的标注画在白色上，显示的就是它设定的颜色。
platform::ScreenFrame plainFrame(const QPoint &origin = {});

// 灰色的画面，红字和白色描边都看得出来。
platform::ScreenFrame grayFrame();

// 每个像素的颜色都不同，位置差一个像素也能查出来。
platform::ScreenFrame gradientFrame();

// 屏幕上有几行文字，lines 是每行的位置和内容，单位是逻辑像素。和真实的界面一样用系统字体。
platform::ScreenFrame textFrame(const QList<std::pair<QPoint, QString>> &lines, int pixelSize = 14);

// textFrame() 里从 pos 开始写的文字，prefix 后面的 text 在屏幕上的范围。
QRect textArea(const QPoint &pos, const QString &prefix, const QString &text);

// 以 center 为正中，在 image 上画一个内容是 text 的二维码，返回它的范围，单位是图片的像素。
QRect drawQr(QImage *image, const QPoint &center, const QString &text,
             ZXing::CharacterSet encoding = ZXing::CharacterSet::UTF8);

// 白色的屏幕上有几个二维码，第一项是二维码正中在屏幕上的位置。
platform::ScreenFrame qrFrame(const QList<std::pair<QPoint, QString>> &codes);

// 长截图用的网页：屏幕上 kArea 里显示 page 的一部分，scroll 是滚动的位置，单位是物理像素。
struct ScrollingPage {
    static constexpr QRect kArea{60, 40, 680, 540};

    QImage page;
    QPoint scroll;
    // 画在网页上面、不跟着滚动的内容，坐标是物理像素。
    std::function<void(QPainter &)> paintFixed = [](QPainter &) { };

    explicit ScrollingPage(const QSize &size = {1360, 9000})
        : page(size, QImage::Format_RGB32)
    {
        page.fill(Qt::white);
        QPainter painter(&page);
        QRandomGenerator random(7);
        // 和真实网页一样大部分是空白，隔一段有几个字或一块颜色。
        for (int y = 10; y < size.height(); y += 44) {
            for (int x = 0; x < size.width(); x += 170) {
                painter.setPen(QColor::fromRgb(random.generate() & 0x7f7f7f));
                painter.drawText(QPoint(x + random.bounded(40), y + 20), QString::number(random.generate()));
            }
            if (random.bounded(4) == 0)
                painter.fillRect(random.bounded(size.width()), y, 60, 30, QColor::fromRgb(random.generate()));
        }
    }

    // 现在整块屏幕的画面。
    QImage screen() const
    {
        QImage image(kScreenSize * kScale, QImage::Format_RGB32);
        image.fill(Qt::darkGray);
        const QRect area(kArea.topLeft() * kScale, kArea.size() * kScale);
        QPainter painter(&image);
        painter.drawImage(area.topLeft(), page, QRect(scroll, area.size()));
        paintFixed(painter);
        painter.end();
        image.setDevicePixelRatio(kScale);
        image.setColorSpace(QColorSpace::DisplayP3);
        return image;
    }

    // 滚动到 position，每次滚动 step，每滚一次就像系统那样送出一帧。
    void scrollTo(const QPoint &position, int step = 90)
    {
        while (scroll != position) {
            const QPoint rest = position - scroll;
            scroll += QPoint(std::clamp(rest.x(), -step, step), std::clamp(rest.y(), -step, step));
            sendFrame();
        }
    }

    void sendFrame() const
    {
        const QRect area = FakeStream::current->area;
        QImage frame = screen().copy(QRect(area.topLeft() * kScale, area.size() * kScale));
        FakeStream::current->onFrame(frame);
    }

    // 网页的 area 范围，带有和截图一样的缩放比例。
    QImage content(const QRect &area) const
    {
        QImage image = page.copy(area);
        image.setDevicePixelRatio(kScale);
        return image;
    }

    // 选区 selection 在网页滚动到 position 时框住的内容。
    QRect visible(const QRect &selection, const QPoint &position) const
    {
        return QRect((selection.topLeft() - kArea.topLeft()) * kScale + position, selection.size() * kScale);
    }
};

// 拼图用的图片，和截图一样是 32 位像素。每个像素的颜色都不同，seed 不同的图片没有相同的颜色。
QImage collagePicture(const QSize &size, int seed);

// 只有一种颜色的图片，在画布和列表里容易找到。
QImage solidPicture(const QSize &size, const QColor &color);

// 把 images 从上到下靠左放在白色背景上，之间空 gap 个像素。
QImage stackedPictures(const QList<QImage> &images, int gap = 0);

// 屏幕上的 area 在导出的图片里的内容。
QImage partOf(const QImage &image, const QRect &area);

// 图片里的文字全部被蓝色的噪点色块盖住，除了空白的地方看不到别的。
bool isCovered(const QImage &image);

// 两张同样大小的图片里不同的像素。
QList<QPoint> changedPixels(const QImage &before, const QImage &after);

// 和 kSelection 一样大的选区里，文字画出来的范围，坐标是截图窗口的逻辑像素，往外取整。
QRect changedArea(const QImage &before, const QImage &after);

#ifdef Q_OS_MACOS
// 读取 AVIF 图片。Qt 打不开，先用系统自带的工具转成 PNG。Windows 没有这样的工具，也不一定装了解码器。
QImage readAvif(const QString &path);
#endif

// 两张图片的不同之处，完全一样时为空。
QString difference(const QImage &actual, const QImage &expected);

// 两张同样大小的图片，每个颜色通道平均差多少，透明的部分按白色算。压缩时稍有损失的图片用它比较。
double averageDifference(const QImage &actual, const QImage &expected);

// pixels 里最多的颜色，换算回 sRGB。边缘有抗锯齿，单个像素的颜色不准。
QColor mainColor(const QImage &image, const QList<QPoint> &pixels);

bool sameColor(const QColor &a, const QColor &b);

// 现在的外观下控件的强调色，和用户在系统里选的无关。
QColor accentColor();

// 同一条曲线从不同的起点画出来，边缘的抗锯齿有细小差别，这里不算不同。
bool looksSame(const QImage &a, const QImage &b, int tolerance = 24);
