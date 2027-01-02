#pragma once

#include <QList>
#include <QPoint>
#include <QRect>

#include <functional>
#include <memory>

namespace stasis::platform {

// 屏幕上的一个窗口。
struct ScreenWindow {
    // 在全局坐标系中的位置和大小，单位是逻辑像素（与 QScreen::geometry() 一致）。
    QRect geometry;
    // 窗口所属程序的进程号，0 表示没有可以识别的界面元素。
    qint64 processId = 0;
};

// 现在屏幕上看得见的窗口，从最上层往下排，不包括桌面和 macOS 的程序坞。本程序的窗口只有贴图和设置这类普通窗口。
// 可以在任何线程调用。
QList<ScreenWindow> visibleWindows();

// 是否已获得读取其他程序界面元素的权限，用户可能只允许了其中几个程序。没有权限的程序只能识别整个窗口。
bool hasElementAccess();

// 向系统申请上面的权限，由系统弹出说明，并打开系统设置里对应的权限页面。
void requestElementAccess();

// 在那个页面上，用户是不是要自己把本程序加进列表，再允许它读取所有程序。为 false 时，打开列表里的开关就行。
bool mustAddForElementAccess();

// 查找其他程序窗口里的界面元素，在后台进行。销毁之后不再调用回调。
class ElementFinder {
public:
    virtual ~ElementFinder() = default;
    // 查找 window 里 pos 处的界面元素，pos 是全局坐标。done 在主线程调用，参数是从最里层到最外层每个元素的范围；
    // 没有权限、程序没有及时响应或者没有元素时为空。上一次的 done 调用之后才能再次查找。
    virtual void find(const ScreenWindow &window, const QPoint &pos, std::function<void(QList<QRect>)> done) = 0;
};

std::unique_ptr<ElementFinder> createElementFinder();

} // namespace stasis::platform
