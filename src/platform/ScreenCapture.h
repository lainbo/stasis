#pragma once

#include "platform/WindowDetection.h"

#include <QImage>
#include <QList>
#include <QPoint>
#include <QRect>
#include <QString>

#include <functional>
#include <memory>

class QColorSpace;
class QScreen;

namespace stasis::platform {

// 指针的图案都在鼠标周围这么远以内，单位是逻辑像素。macOS 的箭头高 40，系统设置里最多放大到 4 倍，
// Windows 上放到最大时高 256。
inline constexpr int kPointerReach = 256;

// 画面里的一小块，格式和整个画面相同。
struct ImagePatch {
    QImage image;
    // 左上角在画面里的位置，单位是物理像素。
    QPoint position;
};

// 一块显示器在按下截图快捷键那一刻的画面。
struct ScreenFrame {
    // 显示器在全局坐标系中的位置和大小，单位是逻辑像素（与 QScreen::geometry() 一致）。
    QRect geometry;
    // 物理像素的截图，不带鼠标指针，devicePixelRatio 和色彩空间都已设置好。
    QImage image;
    // image 里鼠标周围的一块，带着那一刻的指针。鼠标不在这块屏幕附近时为空。
    ImagePatch pointer = {};
};

// 画面在桌面上的位置和大小，单位是逻辑像素。能接在一起的画面，位置和显示器的摆放一致。
QRect placeOnDesktop(const ScreenFrame &frame);
// 两块显示器的画面能不能接成一张。Windows 上逻辑像素的大小跟着显示缩放变，缩放不同的两块接不上。
bool canJoin(const ScreenFrame &first, const ScreenFrame &second);

struct ScreenCaptureResult {
    QList<ScreenFrame> frames;
    // 截图那一刻屏幕上的窗口，和 visibleWindows() 的一样。
    QList<ScreenWindow> windows;
    // 截图失败时的原因，成功时为空。
    QString error;
};

// 是否已获得截屏权限。
bool hasScreenCaptureAccess();

// 向系统申请截屏权限，并打开系统设置里对应的权限页面。
void requestScreenCaptureAccess();

// 提前完成第一次截图才需要的准备，让它少等一会儿。有截屏权限时才能调用。
void prepareScreenCapture();

// screen 的截图使用的色彩空间。显示在 screen 上的图片要先转换成它，颜色才对。
QColorSpace screenColorSpace(QScreen *screen);

// 截取给定的每块显示器，本程序的窗口里只截取贴图和设置这类普通窗口。截图在后台完成，done 在主线程调用。
void captureScreens(const QList<QScreen *> &screens, std::function<void(ScreenCaptureResult)> done);

// 正在进行的连续截取，销毁时停止，之后不再调用回调。
class ScreenStream {
public:
    virtual ~ScreenStream() = default;
};

// 连续截取屏幕上的一块范围，本程序的窗口里只截取设置这类普通窗口。贴图不跟着页面滚动，所以也排除。
// area 是全局坐标系里的逻辑像素，不能跨显示器。
// 开始时和每次画面有变化时调用 onFrame，图片和 ScreenFrame::image 一样是带缩放比例和色彩空间的物理像素。
// 截取失败或者被系统停止时调用 onError，参数是原因。两个回调都在主线程调用。
std::unique_ptr<ScreenStream> startScreenStream(const QRect &area, std::function<void(const QImage &)> onFrame,
                                                std::function<void(const QString &)> onError);

} // namespace stasis::platform
