#pragma once

#include <QtTypes>

#include <memory>

class QPoint;
class QPointF;
class QScreen;
class QWidget;

namespace stasis::platform {

// 让截图覆盖窗口盖住菜单栏、程序坞和全屏应用，并在每个桌面空间都能显示。
// 带有 Qt::WindowTransparentForInput 的窗口不接收鼠标，点击和滚动交给下面的程序。要在窗口显示之前调用。
void prepareOverlayWindow(QWidget *window);

// 把顶层窗口的上边移到全局纵坐标 top（逻辑像素）。
// macOS 上按屏幕缩放比例对齐到物理像素（Retina 屏为 0.5 pt），避免 QWidget::move()
// 的整点台阶感，位置没变时不发冗余消息。
void setWindowTop(QWidget *window, qreal top);

// 让录屏的工具栏和范围上能拖动的边像覆盖窗口一样显示在最上层，点击它们不会把本程序切到前台。
// 本程序不在前台时，鼠标在上面也显示它们自己的指针。要在窗口显示之前调用。
void prepareRecordingControl(QWidget *window);

// 让贴图和授权步骤显示在普通窗口和全屏应用上层，并在每个桌面空间都能显示。菜单栏、程序坞和系统的对话框仍然在它上面。
// 点击它们不会把本程序切到前台，鼠标在上面时仍然显示它们自己的指针。显示之前和改了窗口标志之后都要调用。
void preparePinnedWindow(QWidget *window);

// 贴图不再接收键盘输入，把按键还给用户正在使用的程序。
void releaseKeyboard(QWidget *window);

// 窗口不再接收鼠标，点击和滚动交给下面的程序。
void releaseMouse(QWidget *window);

// 让菜单、选色面板这类弹出窗口始终显示在覆盖窗口上层。
// Qt 可能在每次弹出时重建原生窗口，所以每次显示之前都要调用。
void preparePopupWindow(QWidget *popup);

// 让画阴影的窗口 shadow 和 owner 显示在同一层、同样的桌面空间里。owner 的层级要已经定好，每次显示 shadow 之前调用。
void prepareShadowWindow(QWidget *shadow, QWidget *owner);

// 让本程序弹出的对话框显示在覆盖窗口上层，销毁时停止。
class DialogRaiser {
public:
    virtual ~DialogRaiser() = default;
};
std::unique_ptr<DialogRaiser> raiseDialogs();

// 让系统重新显示本程序现在的鼠标指针。鼠标移动得很快时（比如左右晃动），macOS 会把指针换成箭头，
// 而且不通知程序，所以每次移动鼠标都要调用。
void refreshCursor();

// 把鼠标指针移到 pos，单位是全局逻辑像素。系统不会为此发送鼠标事件。
void moveCursor(const QPoint &pos);

// 全局坐标 pos 在 screen 的坐标系里的位置。macOS 上全部屏幕共用一个坐标系。Windows 上每块屏幕的坐标从自己的左上角
// 开始，单位跟着显示缩放变，互相接不上，而窗口的位置按窗口中心所在的屏幕计算。
QPointF positionOn(const QPointF &pos, const QScreen *screen);

// 把本程序切到前台，让覆盖窗口接收键盘输入，并记下之前在前台的程序。
void activateApp();

// 把前台交还给 activateApp() 之前的程序，方便用户直接粘贴截图。
void restorePreviousApp();

// 让标题栏和 window 的侧栏连成一片，返回侧栏顶上要给标题栏的按钮留多高。要在窗口显示之前调用。
// macOS 上内容一直排到窗口的顶上，标题栏只剩下按钮，拖动顶上的空白处可以移动窗口。Windows 上标题栏还在内容上面，
// 颜色和侧栏一样，用 QPalette::AlternateBase。
int blendTitleBar(QWidget *window);

// 显示设置这类普通窗口，把它和本程序切到最前面。这时开始截图，结束后仍然回到这个窗口。
void showInFront(QWidget *window);

// 普通窗口关闭以后，把前台交还给用户上一个使用的程序。
void leaveFront();

} // namespace stasis::platform
