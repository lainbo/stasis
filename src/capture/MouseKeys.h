#pragma once

#include <QKeyCombination>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>

class QKeyEvent;

namespace stasis {

// 用 W、A、S、D 和方向键移动鼠标：按一下移动 1 个逻辑像素，按住时连续移动，按住两个相邻的方向键走斜线。
// macOS 的指针只能停在整数的逻辑像素上，Retina 屏幕上也不能只移动 1 个物理像素。
// 移动的是系统的鼠标指针，窗口收到的也是普通的鼠标移动，所以框选、画标注、拖手柄、拖贴图都能用，不需要各自处理按键。
class MouseKeys : public QObject {
public:
    // window 接收键盘输入时可以用按键移动鼠标。
    static void enableIn(QWidget *window);
    // 是不是用来移动鼠标的按键，按住 Shift 时也是。
    static bool movesMouse(QKeyCombination keys);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    explicit MouseKeys(QObject *parent);

    // 正在按住鼠标，按的键是不是不能触发快捷键。
    static bool blocksShortcut(const QKeyEvent *event);
    // 返回是不是用来移动鼠标的按键，receiver 是收到它的控件。
    bool press(QWidget *receiver, const QKeyEvent *event);
    void release(int key);
    void stop();
    // 按住的键已经过了一段时间，连续移动。
    void repeat();
    void move(const QPoint &offset);

    // 现在按住的键。
    QList<int> m_held;
    // 接收按键的窗口。
    QPointer<QWidget> m_window;
    // 按下鼠标的窗口，松开之前鼠标移动都发给它。
    QPointer<QWindow> m_pressed;
    QTimer m_timer;
};

} // namespace stasis
