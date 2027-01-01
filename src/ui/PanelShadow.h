#pragma once

#include <QPointer>
#include <QWidget>

#include <functional>

class QPainter;

namespace stasis::ui {

// 给窗口里的 panel 加上阴影，只在浮岛样式里画。阴影在面板的矩形外面，不接收鼠标，跟着面板移动、显示和隐藏。
// 面板所在的窗口要比面板大，放得下阴影。
void addPanelShadow(QWidget *panel);

// 给现在直接放在 window 里的每块面板加上阴影。
void addPanelShadows(QWidget *window);

// panel 所在的窗口和它差不多大，比如提示、菜单、浮在屏幕上的工具栏，阴影画不进去。给它配一个只画阴影的窗口，
// 不接收鼠标，跟着面板移动、显示、隐藏和变透明。同一个窗口里的几块面板共用一个，阴影不盖到别的面板上。
// always 为 false 时只在浮岛样式里有阴影。
void addWindowShadow(QWidget *panel, bool always = false);

// 给现在直接放在 window 里的每块面板配上这样的阴影。
void addWindowShadows(QWidget *window);

// window 是装着 panel 的弹出窗口，也可以就是 panel 自己。有自己的阴影时不要系统给窗口的阴影。
void addPopupShadow(QWidget *window, QWidget *panel, bool always = false);

// 阴影最多伸到面板外面多远。
QMargins panelShadowReach();

// panel 现在有没有阴影。
bool hasPanelShadow(const QWidget *panel);

// panel 的透明效果变了以后，重画它的阴影。
void updatePanelShadow(const QWidget *panel);

// window 里的 area 是要导出的画面，旁边的面板的阴影不盖到它上面，看到的才和导出的一样。面板在 area 里时照常画。
void keepPanelShadowsOff(QWidget *window, const QRect &area);

// 在 window 里的 panel 四周画大小是 size 的面板的阴影。切换面板时 panel 每帧都不一样大，size 不变，
// 才不用每帧重新模糊。面板自己的范围里不画，半透明的面板才不会发暗。
void paintPanelShadow(QPainter &painter, const QWidget *window, const QRectF &panel, const QSize &size);

// 专门画阴影的一层，在同一个窗口里所有的面板下面，面板之间不会互相蒙上阴影。
class PanelShadowLayer : public QWidget {
public:
    // paint 用 parent 的坐标画。
    PanelShadowLayer(QWidget *parent, std::function<void(QPainter &)> paint);

    // 放到画得下 panels 的阴影的地方。
    void cover(const QRect &panels);

    // 用 parent 的坐标画出阴影。
    void paint(QPainter &painter) const;

    // 要画的阴影变了以后重画。
    void refresh();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    std::function<void(QPainter &)> m_paint;
    // parent 所在的窗口用 addWindowShadow() 配的那个窗口，阴影画在它里面。
    QPointer<QWidget> m_windowShadow;
};

} // namespace stasis::ui
