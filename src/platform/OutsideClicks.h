#pragma once

#include <QPoint>
#include <Qt>

#include <functional>
#include <memory>

namespace stasis::platform {

// 正在进行的监听，销毁时停止，之后不再调用回调。
class OutsideClickWatcher {
public:
    virtual ~OutsideClickWatcher() = default;
};

// 在其他程序的窗口上按下鼠标左键、中键或右键时调用 onPress，参数是按键和全局坐标。
// 只是旁观，那个程序仍然会收到这次点击。本程序的窗口收到的点击不算。
// 回调在主线程调用，可以在回调里销毁返回的对象。
std::unique_ptr<OutsideClickWatcher> watchOutsideClicks(std::function<void(Qt::MouseButton, const QPoint &)> onPress);

// 在其他程序的窗口上按了右键，截图窗口已经盖住它以后调用，关闭它弹出的菜单。菜单稍后才弹出来也会关闭。
void closeOutsideMenus();

} // namespace stasis::platform
