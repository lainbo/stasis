#pragma once

#include "capture/CaptureOverlay.h"
#include "platform/ScreenCapture.h"
#include "platform/WindowDetection.h"

#include <QList>

namespace stasis {

// 截图界面在某一刻的样子。
struct CaptureMoment {
    // 每块显示器上的内容。
    QList<CaptureOverlay::Content> screens;
    // 那时屏幕上的窗口，见 platform::ScreenCaptureResult。
    QList<platform::ScreenWindow> windows;
    // 见 ToolState 里的同名函数。
    int nextNumber = 1;
    int dimming = 0;
};

// 以前每次截图完成时的样子，可以回去继续编辑。
// 只放在内存里，退出 Stasis 后不保留：保存的是整块屏幕的原图，马赛克下面的内容也看得见。
class CaptureHistory {
public:
    // 用户最多可以设置成记住几次。
    static constexpr int kMaxLimit = 20;

    // 记住最近的几次，保存在 QSettings 里。
    int limit() const;
    // 改小时马上忘掉多出来的。
    void setLimit(int limit);

    void add(CaptureMoment moment);
    // 从旧到新排列，每次的 screens 依次对应 frames 里的显示器。当时没有的显示器用 frames 里的画面。
    // 选区所在的显示器已经断开的不包括在内。
    QList<CaptureMoment> momentsOn(const QList<platform::ScreenFrame> &frames) const;

private:
    // 忘掉最早的，直到不超过 limit()。
    void trim();

    QList<CaptureMoment> m_moments;
};

} // namespace stasis
