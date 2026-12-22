#pragma once

#include "capture/ScrollStitcher.h"
#include "platform/OutsideClicks.h"
#include "platform/ScreenCapture.h"

#include <QImage>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QRect>

#include <memory>
#include <optional>

class QAction;
class QWidget;

namespace stasis {

class CaptureToolbar;
class ScrollPreview;

// 停下来画标注时显示的长图。
struct LongImage {
    QImage image;
    Qt::Orientation direction;
    // 长图的左上角在内容里的位置，单位是逻辑像素。内容的坐标在开始长截图时和屏幕的坐标相同，
    // 之后跟着页面滚动，标注按它留在原来的内容上。
    QPointF origin;
    // 选区在屏幕上的位置，和它框住的内容从长图的哪里开始，单位是逻辑像素。
    QRect selection;
    int viewStart;
    // 拼出 image 的数据，用来画缩略图。
    std::shared_ptr<const ScrollStitcher> stitcher;
};

// 长截图的滚动过程。截图窗口收起，露出真实的画面，用户滚动选区下面的页面，这里连续截屏并拼成长图。
// 屏幕上有几个窗口：选区外的遮罩和边框、工具栏、缩略图，以及选区两端用来微调的把手。
class ScrollCapture : public QObject {
    Q_OBJECT

public:
    // screen 是显示器在全局坐标系里的位置，selection 从显示器的左上角算起，scale 是屏幕的缩放比例。
    // toolbarItems 见 CaptureToolbar。
    ScrollCapture(const QRect &screen, const QRect &selection, qreal scale, Qt::Orientation direction,
                  const QList<QList<QAction *>> &toolbarItems);
    ~ScrollCapture() override;

    // 显示窗口，开始或接着截取。
    void start();
    // 工具栏接收键盘输入，快捷键在滚动时也能用。
    void activate();
    // 收起窗口，停止截取。拼好的内容还在，可以再次开始。
    void stop();
    // 换一个滚动方向，从现在的画面重新开始拼。
    void setDirection(Qt::Orientation direction);
    // 还没有截到画面时返回空。
    std::optional<LongImage> result() const;

signals:
    // 在这块屏幕上按了鼠标中键。
    void pinRequested();
    // 在这块屏幕的 pos 按了鼠标右键。
    void backRequested(const QPoint &pos);

private:
    class Frame;
    class EdgeHandle;

    bool isVertical() const { return m_direction == Qt::Vertical; }
    // 沿滚动方向和垂直于滚动方向的坐标。
    int along(const QPoint &point) const { return isVertical() ? point.y() : point.x(); }
    int toPixels(int distance) const { return qRound(distance * m_scale); }
    // 从选区现在的位置开始拼一张新的长图。
    std::shared_ptr<ScrollStitcher> createStitcher() const;
    void startStream();
    void addFrame(const QImage &frame);
    // 把选区的一端移到离按下时 offset 远的地方。
    void dragEdge(bool isStart, const QPoint &offset);
    // 摆放工具栏，更新并摆放缩略图。
    void updatePanels();
    void placeHandles();

    QRect m_screen;
    QRect m_selection;
    qreal m_scale = 1;
    Qt::Orientation m_direction;
    std::shared_ptr<ScrollStitcher> m_stitcher;
    // 换方向之前页面已经滚动了多远，单位是物理像素。
    QPoint m_scrolled;
    std::unique_ptr<Frame> m_frame;
    // 工具栏和缩略图各在一个透明窗口里。
    std::unique_ptr<QWidget> m_toolbarWindow;
    CaptureToolbar *m_toolbar = nullptr;
    std::unique_ptr<QWidget> m_previewWindow;
    ScrollPreview *m_preview = nullptr;
    std::unique_ptr<EdgeHandle> m_startHandle;
    std::unique_ptr<EdgeHandle> m_endHandle;
    // 按下把手时的选区。
    QRect m_pressSelection;
    std::unique_ptr<platform::ScreenStream> m_stream;
    // 滚动时鼠标直接操作下面的页面，这里的窗口收不到中键和右键。
    std::unique_ptr<platform::OutsideClickWatcher> m_outsideClicks;
};

} // namespace stasis
