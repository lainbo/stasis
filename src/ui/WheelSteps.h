#pragma once

class QWheelEvent;

namespace stasis::ui {

// 把滚轮和触摸板的滚动换算成一格一格的调整。
class WheelSteps {
public:
    // 这次滚了几格，向上是正数。触摸板每滑动 touchpadPixels 像素算一格，不够一格的留到下次。
    int add(const QWheelEvent *event, int touchpadPixels);
    // 丢掉还不够一格的滚动量。
    void reset() { m_remainder = 0; }

private:
    int m_remainder = 0;
};

} // namespace stasis::ui
