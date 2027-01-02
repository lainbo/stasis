#pragma once

#include <QEasingCurve>
#include <QPixmap>
#include <QRect>
#include <QVariantAnimation>

#include <functional>

class QStackedWidget;
class QWidget;

namespace stasis::ui {

// 屏幕每刷新一次，动画走一步。Qt 自带的定时器固定每 16 毫秒走一步，和屏幕的刷新对不上，看得出跳帧。
// 程序启动时调用一次，之后才能播放下面的动画。
void installSmoothAnimations();

// 面板、弹窗和页面切换的轻量过渡动画。
inline constexpr int kFadeInDuration = 160;
inline constexpr int kFadeOutDuration = 120;
inline constexpr int kSwitchDuration = 220;

// 参考 Motion / Apple 界面的贝塞尔缓动曲线：
// - easeOut()：快速响应、柔和落停，用于面板滑入、淡入和页内展开；
// - easeOutSoft()：比 easeOut() 稍缓的减速尾巴，用于顶部抽屉类窗口上下滑入；
// - easeInOut()：自然起步、顺滑减速，用于导航条与标签选中底色块的滑动；
// - easeExit()：轻快离场，用于收起与退场；
// - easeOutEven()：Motion 自带的 easeOut，一开始就走、中间走得匀，用于开关；
// - ease()：Motion 的默认曲线，用于鼠标停留时的底色。
QEasingCurve easeOut();
QEasingCurve easeOutSoft();
QEasingCurve easeOutEven();
QEasingCurve easeInOut();
QEasingCurve easeExit();
QEasingCurve ease();

// 自己画的过渡：从现在的值平滑变到新的值，中途改变目标时接着现在的值走。值可以是数或矩形。
class Motion : public QVariantAnimation {
public:
    // 每变一次重画一次 widget。
    Motion(QWidget *widget, const QVariant &value);
    // 每变一次调用一次 onChanged。
    Motion(QObject *parent, const QVariant &value, std::function<void()> onChanged);

    qreal value() const { return m_value.toReal(); }
    QRectF rect() const { return m_value.toRectF(); }

    void play(const QVariant &target, int duration, const QEasingCurve &curve);
    // 停下来，直接变成 value。
    void jump(const QVariant &value);

private:
    void change(const QVariant &value);

    QVariant m_value;
    std::function<void()> m_onChanged;
};

// 控件在切换或收起前的画面快照和屏幕位置，用于平滑过渡。
struct Snapshot {
    QPixmap pixmap;
    QRect globalRect;
    // 控件有没有阴影。画面里不包括它。
    bool hasShadow = false;

    bool isValid() const { return !pixmap.isNull(); }
};

// 抓取 widget 的透明底快照，保留圆角透明区域，用于过渡动画。
Snapshot captureSnapshot(QWidget *widget);

// 切换 QStackedWidget 的当前页，把整页（包含滚动区和卡片）一起做交叉淡入淡出。
void crossfadeSwitch(QStackedWidget *stack, int index, int duration = kSwitchDuration);

// 截图窗口里的面板分成几层，每一层同时只显示一块，各自滑入滑出。
enum class PanelLayer { Secondary, Tertiary, QrCard };

// 在 container 里沿向左方向切换 layer 这一层的面板：
// - 只有 incoming：向右偏移一点再向左淡入到原位；
// - 只有 outgoing：向左偏移并淡出；
// - 两者都有：旧面板先向左退场，不等淡到完全透明就衔接新面板从右向左平滑滑入。
// 同一层若正在播退场动画且随后传入 incoming，会自动衔接为两段交叠切换。
void slidePanel(QWidget *container, PanelLayer layer, Snapshot outgoing, QWidget *incoming);

// 立即隐藏 panel，画面留在原处向左淡出。
void slidePanelOut(QWidget *panel, PanelLayer layer);

// 立即停止 container 里 layer 这一层正在播的滑动，并恢复被遮住面板的显示。
void stopSlidePanel(QWidget *container, PanelLayer layer);

// 让子控件淡入显示。已经显示着或正在淡入时什么都不做，播完后移除透明效果，不留额外开销。
void fadeIn(QWidget *widget, int duration = kFadeInDuration);

// 让顶层窗口从透明淡入到完全不透明。已经完全显示着时不重复播动画。
void fadeWindowIn(QWidget *window, int duration = kFadeInDuration);

// 让顶层窗口淡出，播完后调用 onFinished。中途重新显示时会被 fadeWindowIn() 或 stopWindowFade() 停掉。
void fadeWindowOut(QWidget *window, int duration, std::function<void()> onFinished);

// 停掉顶层窗口正在播的淡入或淡出，不透明度恢复为 1。
void stopWindowFade(QWidget *window);

} // namespace stasis::ui
