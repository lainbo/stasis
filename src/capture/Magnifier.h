#pragma once

#include "platform/ScreenCapture.h"

#include <QColorTransform>
#include <QHash>
#include <QPoint>
#include <QWidget>

class QKeyEvent;
class QLabel;

namespace stasis {

// 跟着鼠标的放大镜：放大显示鼠标周围的像素，下面是鼠标处的坐标和颜色，按 C 复制颜色值。
// 所有截图窗口共用一个，鼠标在哪个窗口上就显示在哪里。它自己监听这些窗口的鼠标和键盘，截图窗口不知道它的存在。
class Magnifier : public QWidget {
    Q_OBJECT

public:
    // 用户有没有打开这个功能，默认打开。
    static bool isEnabled();

    Magnifier();

    // 在 overlay 上使用，frame 是它显示的画面。画面换了要再次调用。
    void watch(QWidget *overlay, const platform::ScreenFrame &frame);
    // 框选时才需要，停用后隐藏，也不处理按键。
    void setActive(bool active);
    // 鼠标移到 overlay 的 pos。
    void pointAt(QWidget *overlay, const QPointF &pos);

signals:
    // 颜色值已经写入剪贴板。
    void colorCopied();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    // receiver 收到了鼠标在 pos 的事件。拖动时事件都发给按下的窗口，鼠标可能在另一块屏幕上。
    void trackMouse(QWidget *receiver, const QPointF &pos);
    // 换成放大 frame 里的像素。
    void showFrame(const platform::ScreenFrame &frame);
    // 返回是不是放大镜用的按键。
    bool pressKey(const QKeyEvent *event);
    void updateText();

    QHash<QWidget *, platform::ScreenFrame> m_frames;
    bool m_active = false;
    // 鼠标所在屏幕的画面，和它的颜色到 sRGB 的转换。
    platform::ScreenFrame m_frame;
    QColorTransform m_toSRgb;
    // 鼠标指着的像素在画面里的位置。
    QPoint m_pixel;
    // 颜色值写成 RGB，否则是 HEX。
    bool m_rgb;
    // 坐标从鼠标所在屏幕的左上角算起，否则从主屏幕的左上角算起。
    bool m_relative;
    QLabel *m_coordinates = nullptr;
    // 色块的位置，颜色由放大镜自己画。
    QWidget *m_swatch = nullptr;
    QLabel *m_color = nullptr;
    // 按 P 以后坐标从哪里算起。
    QLabel *m_originHint = nullptr;
};

} // namespace stasis
