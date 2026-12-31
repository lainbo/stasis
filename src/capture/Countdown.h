#pragma once

#include "platform/GlobalHotkey.h"
#include "platform/ScreenRefresh.h"

#include <QObject>
#include <QRect>
#include <QRectF>
#include <QTimer>

#include <memory>
#include <vector>

namespace stasis {

class AreaFrame;

// 延时截图的倒数。屏幕上只有要截的范围的边框，和旁边写着还剩几秒的方块，用户可以操作下面的程序。
class Countdown : public QObject {
    Q_OBJECT

public:
    // screen 是显示器在全局坐标系里的位置，area 是要截的范围，从显示器的左上角算起。
    Countdown(int seconds, const QRect &screen, const QRectF &area, QObject *parent);
    ~Countdown() override;

    // 要截的范围还铺到了另一块显示器，screen 和 area 同上。在 start() 之前调用。
    void addScreen(const QRect &screen, const QRectF &area);
    void start();
    // 停止倒数，从屏幕上消失。
    void stop();

signals:
    void finished();
    // 用户点了方块，或者按了 Esc。
    void canceled();

private:
    class Dial;

    std::vector<std::unique_ptr<AreaFrame>> m_frames;
    std::unique_ptr<Dial> m_dial;
    // 不用动画计时：别的动画启动时，所有动画共用的时钟会少走一段。
    QTimer m_time;
    // 屏幕每刷新一次，重画还剩多少时间。
    std::unique_ptr<platform::ScreenRefreshWatcher> m_refresh;
    // 用户正在使用别的程序，只有全局快捷键收得到按键。
    platform::GlobalHotkey m_cancelKey;
};

} // namespace stasis
