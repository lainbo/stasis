#pragma once

#include "capture/AnnotationView.h"
#include "capture/ScaledImage.h"

#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QTimer>
#include <QWidget>

#include <optional>

class QScreen;

namespace stasis {

// 固定在屏幕上的一张图片，一直显示在其他窗口上面。拖动可以移动，拖边和角可以缩放，滚轮调不透明度，
// 右键打开菜单，双击关闭。标注时图片旁边多了工具栏，图片和工具栏以外的点击仍然交给下面的程序。
// 标注一直单独保存，翻转、旋转或缩放以后也能修改。
class PinnedImage : public AnnotationView {
    Q_OBJECT

public:
    // 图片的左上角放在 topLeft，按 image 的缩放比例显示。比 screen 大时缩小，并移到 screen 里面。
    // 位置都是全局坐标。关闭后自动销毁。
    PinnedImage(const QImage &image, const QPoint &topLeft, const QRect &screen);

    // 显示出来，不影响正在使用的程序。
    void showPinned();

protected:
    // 图片可能有一部分在屏幕外，文字放在看得见的部分里面。
    QRect frame() const override;
    QRect exportedArea() const override { return {QPoint(), m_image.deviceIndependentSize().toSize()}; }
    QPoint canvasOffset() const override { return m_place.topLeft() - pos(); }
    Target targetAt(const QPointF &pos) const override;
    bool isFrameEdge(const QPoint &pos) const override;
    QCursor frameCursor(const QPoint &pos) const override;
    void pressFrame(QMouseEvent *event) override;
    bool dragFrame(QMouseEvent *event) override;
    void releaseFrame(QMouseEvent *event) override;
    void handlesChanged() override { updatePanels(); }
    // 图片放在 m_place。标注时窗口还要放得下工具栏，以及露在图片外面的手柄。
    void updatePanels() override;

    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    // 正在进行的拖动。
    struct Drag {
        // 按下鼠标时的位置，全局坐标，和 place 按同一块屏幕计算。
        QPoint pos;
        QRect place;
        // 拖动的边，角是相邻的两条边。为空时移动整张图片。
        Qt::Edges edges;
        // 现在是不是宽和高分开变。
        bool stretching = false;
    };

    PinnedImage(const QImage &image, const QPoint &topLeft, const QRect &screen, ToolState *tools);

    // pos 从图片的左上角算起。
    Qt::Edges edgesAt(const QPoint &pos) const;
    // 图片原来的大小，单位是逻辑像素。拉伸过时是拉伸以后的。
    QSizeF naturalSize() const { return QSizeF(m_pixels) / m_original.devicePixelRatio(); }
    // 放大到原来大小的 scale 倍时的大小，太大或太小时取最近的边界值。
    QSize sizeAt(qreal scale) const;
    // 鼠标移动 offset 后图片的位置和大小。
    QRect resized(const Drag &drag, const QPoint &offset) const;
    // 图片所在的屏幕。
    const QScreen *currentScreen() const { return screenFor(m_place); }
    // place 按哪块屏幕的坐标系计算。
    const QScreen *screenFor(const QRect &place) const;
    // 拖着图片移动，鼠标在全局坐标 mouse 时图片的位置。
    QRect moved(const Drag &drag, const QPointF &mouse) const;
    // 移动或缩放，标注跟着变。
    void setPlace(const QRect &place);
    // 改显示缩放或拔掉显示器时，系统会移动窗口，改变它的大小。图片跟着变。
    void followWindow();
    // 图片的内容、形状或显示的大小变了，更新标注用的图片。
    void updateImage();
    // 翻转或旋转整张图片。
    void transform(const QTransform &transform);
    // 在左上角显示现在的不透明度，几秒后消失。
    void showOpacity();
    // 平时点贴图不影响正在使用的程序，标注和拖动贴图时才接收键盘输入。
    void setTakesKeyboard(bool takes);
    // 拖动贴图时它也接收键盘输入，不在标注时要停用标注的快捷键。
    void setAnnotating(bool annotating);
    void annotate();
    void finish();
    // 复制和保存的图片：和看到的形状一样，带有标注，像素和原来一样多。
    QImage result() const;
    void save();

    // 没有标注的图片。
    QImage m_original;
    // 复制和保存的图片有多少像素。长宽比改变过时和 m_original 不同。
    QSize m_pixels;
    ScaledImage m_shown;
    // 图片在屏幕上的位置，全局坐标。
    QRect m_place;
    // 按 m_place 放好的窗口。实际的窗口和它不同，说明系统动过。
    QRect m_window;
    std::optional<Drag> m_drag;
    QAction *m_finishAction = nullptr;
    QMenu m_menu;
    // 显示不透明度的窗口。单独一个窗口，贴图很透明时也看得清。
    QWidget m_opacityWindow;
    QLabel m_opacityLabel;
    QTimer m_opacityTimer;
    // 正在标注时，之前的不透明度。标注时完全不透明。
    std::optional<qreal> m_opacity;
};

} // namespace stasis
