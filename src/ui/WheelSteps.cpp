#include "ui/WheelSteps.h"

#include <QWheelEvent>

namespace stasis::ui {

int WheelSteps::add(const QWheelEvent *event, int touchpadPixels)
{
    // 惯性滚动是手指离开触摸板后系统补发的，不算用户的调整。
    if (event->phase() == Qt::ScrollMomentum)
        return 0;
    // 触摸板的滑动带有滚动阶段，按滑动的像素计算；鼠标滚轮每格固定是 120。
    const bool touchpad = event->phase() != Qt::NoScrollPhase;
    int delta = touchpad ? event->pixelDelta().y() : event->angleDelta().y();
    // 打开“自然滚动”时系统把方向反了过来，这里还原成手指和滚轮的实际方向：向上是增加，向下是减少。
    if (event->inverted())
        delta = -delta;
    const int unit = touchpad ? touchpadPixels : QWheelEvent::DefaultDeltasPerStep;
    m_remainder += delta;
    const int steps = m_remainder / unit;
    m_remainder -= steps * unit;
    return steps;
}

} // namespace stasis::ui
