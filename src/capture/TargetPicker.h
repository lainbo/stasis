#pragma once

#include "platform/WindowDetection.h"
#include "ui/Motion.h"

#include <QDeadlineTimer>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QTimer>

#include <memory>
#include <optional>

namespace stasis {

// 智能窗口识别：找出鼠标指向的窗口或窗口里的界面元素，作为预览的截图范围。所有截图窗口共用，坐标都是全局逻辑像素。
// 窗口在截图时已经记下，马上就能显示；元素要问窗口所属的程序，它可能很慢，所以同一时间只问一次，也不问得太密。
// 回答之前显示整个窗口或上一个元素，鼠标在这期间经过的地方都跳过，只问最后停下的位置。
class TargetPicker : public QObject {
    Q_OBJECT

public:
    // 没有窗口的地方识别为 screens 里的整块屏幕。
    TargetPicker(const QList<QRect> &screens, QObject *parent);

    // 换成另一组窗口，从最上层往下排。收起预览，直到再次调用 pointAt()。
    void setWindows(const QList<platform::ScreenWindow> &windows);

    // 识别出的范围，没有在预览时为空。
    QRect target() const { return m_levels.value(m_level); }
    // 正在跟着识别的鼠标位置，没有预览，或者预览停住时为空。
    std::optional<QPoint> pos() const { return m_pos; }
    // 预览框要框住的范围。识别出的范围稳定下来以后才跟上，鼠标扫过的元素大小不一，跟着每一个变会闪。
    QRect framed() const { return m_framed; }
    // 预览框现在的位置，正在平滑地移到 framed()。
    QRect shown() const { return m_motion.rect().toRect(); }

    // 已经有选区时不需要识别，停用后没有预览。
    void setEnabled(bool enabled);
    // 鼠标移到 pos。
    void pointAt(const QPoint &pos);
    // 预览框马上到达鼠标下面识别出的范围，停在那里，直到再次调用 pointAt()。
    void freeze();
    // 收起预览，直到再次调用 pointAt()。
    void clear();
    // 往外扩大 steps 层，负数是往里缩小。
    void changeLevel(int steps);
    // 在识别界面元素和只识别整个窗口之间切换。
    void toggleElements();

signals:
    // framed() 或者 shown() 变了。
    void previewChanged();

private:
    // 问程序现在的位置有哪些元素。离上一次太近时等一会再问。
    void findElements();
    void takeElements(const QList<QRect> &elements);
    void setLevels(const QList<QRect> &levels, qsizetype level);
    // 预览框开始移到识别出的范围。
    void moveToTarget();
    // 预览框直接到达识别出的范围，不播放动画。
    void showTarget();

    QList<QRect> m_screens;
    // 最后是 m_screens。
    QList<platform::ScreenWindow> m_windows;
    std::unique_ptr<platform::ElementFinder> m_finder;
    bool m_enabled = true;
    bool m_findsElements = true;
    // 见 pos()。
    std::optional<QPoint> m_pos;
    // 鼠标所在的窗口在 m_windows 里的位置。
    qsizetype m_window = -1;
    // 鼠标处从最里层的元素到整个窗口的范围，一层比一层大。
    QList<QRect> m_levels;
    qsizetype m_level = 0;
    // 已经问了程序，还没有回答。
    bool m_finding = false;
    // 到这个时间才能再问。
    QDeadlineTimer m_nextFind;
    // 到时间就问。
    QTimer m_findTimer;
    // 鼠标停着不动时，隔多少毫秒再问一次。
    int m_retryDelay = 0;
    QRect m_framed;
    // 识别出的范围这么久没有再变，就移动预览框。
    QTimer m_settle{this};
    // 预览框现在的位置，见 shown()。
    ui::Motion m_motion{this, QRect(), [this] { emit previewChanged(); }};
};

} // namespace stasis
