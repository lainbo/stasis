#pragma once

#include <QImage>
#include <QList>
#include <QRect>
#include <QString>

#include <functional>

class QScreen;

namespace stasis::platform {

// 一块显示器在按下截图快捷键那一刻的画面。
struct ScreenFrame {
    // 显示器在全局坐标系中的位置和大小，单位是逻辑像素（与 QScreen::geometry() 一致）。
    QRect geometry;
    // 物理像素的截图，devicePixelRatio 和色彩空间都已设置好。
    QImage image;
};

struct ScreenCaptureResult {
    QList<ScreenFrame> frames;
    // 截图失败时的原因，成功时为空。
    QString error;
};

// 是否已获得截屏权限。
bool hasScreenCaptureAccess();

// 向系统申请截屏权限，并打开系统设置里对应的权限页面。
void requestScreenCaptureAccess();

// 截取给定的每块显示器，排除本程序自己的窗口。截图在后台完成，done 在主线程调用。
void captureScreens(const QList<QScreen *> &screens,
                    std::function<void(ScreenCaptureResult)> done);

} // namespace stasis::platform
