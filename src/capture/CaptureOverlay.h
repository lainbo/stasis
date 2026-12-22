#pragma once

#include "capture/AnnotationView.h"
#include "capture/RegionSelector.h"
#include "capture/ScrollCapture.h"
#include "platform/ScreenCapture.h"

#include <QFont>
#include <QImage>
#include <QList>
#include <QRegion>
#include <QString>

#include <memory>
#include <optional>

class QAction;

namespace stasis {

class ScrollPreview;
class TargetPicker;

// 盖在一块显示器上的截图窗口：显示定格的画面，处理这块屏幕上的选区，选区里可以画标注。
// 长截图停下来以后，选区里显示长图的一部分，可以翻看，标注画在长图上。
class CaptureOverlay : public AnnotationView {
    Q_OBJECT

public:
    // toolbarItems 显示在选区旁的工具栏里（格式见 CaptureToolbar），这些动作的快捷键在这个窗口里始终可用。
    // tools 是所有截图窗口共用的标注工具状态，picker 是共用的智能窗口识别。
    CaptureOverlay(const platform::ScreenFrame &frame, const QList<QList<QAction *>> &toolbarItems, ToolState *tools,
                   TargetPicker *picker);
    ~CaptureOverlay() override;

    bool hasSelection() const { return m_selector.hasSelection(); }
    QRect selection() const { return m_selector.rect(); }
    // 正在拖出选区，或者拖动它的边或角。
    bool isResizingSelection() const { return m_selector.isResizing(); }
    // 一个逻辑像素对应几个截图的像素。
    qreal imageScale() const { return m_image.devicePixelRatio(); }
    // 清除选区和上面的标注。
    void clearSelection();

    // 换成长截图，之前画的标注留在原来的内容上。选区从此固定。
    void showLongImage(const LongImage &image);

    // 选区内的原始像素加上标注，带有显示器的色彩空间，DPI 按屏幕缩放比例设置。长截图返回整张长图。
    QImage selectedImage() const;

signals:
    void selectionStarted();
    void selectionChanged();
    // 双击选区。
    void confirmRequested();
    // 有选区时按了鼠标中键。
    void pinRequested();

protected:
    QRect frame() const override { return m_selector.rect(); }
    // 普通截图铺满窗口，长图随着翻看移动。
    QPoint imageOffset() const override;
    bool isFrameEdge(const QPoint &pos) const override;
    QCursor frameCursor(const QPoint &pos) const override;
    void pressFrame(QMouseEvent *event) override;
    bool dragFrame(QMouseEvent *event) override;
    void releaseFrame(QMouseEvent *event) override;
    void updatePanels() override;

    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    // 长截图的显示状态。
    struct LongView {
        Qt::Orientation direction;
        std::shared_ptr<const ScrollStitcher> stitcher;
        // 长图的左上角在内容里的位置，见 LongImage::origin。
        QPointF origin;
        // 选区里显示的内容从长图的哪里开始，单位是逻辑像素。
        int start;
    };

    // 会被导出的画面，坐标从截图画面的左上角算起。只有长截图时和看得见的画面不同。
    QRect exportedArea() const;
    // 翻到最后时，选区里显示的内容从长图的哪里开始。
    int lastViewStart() const;
    // 翻到长图的 start 处，超出范围时停在两头。
    void setViewStart(int start);
    // 滚轮或触摸板翻看长图。
    void scrollLongImage(const QWheelEvent *event);
    // 更新缩略图，放在不和 panels 重叠的地方。
    void updatePreview(const QRect &panels);
    RegionSelector::Handle selectionHandleAt(const QPoint &pos) const;

    QRect toPixels(const QRect &rect) const;
    // 全局坐标的 rect 在这块屏幕上的部分，换算到窗口里的坐标。
    QRect onScreen(const QRect &rect) const;
    // framed 是标签说明的选区或预览框。
    QRect sizeLabelRect(const QRect &framed, const QString &text) const;
    QString sizeLabelText() const;
    QRect decorationBounds() const;
    // 预览框移动或者换了范围。
    void onPreviewChanged();
    void paintSelection(QPainter &painter, const QRect &dirty);
    void paintPreview(QPainter &painter, const QRect &dirty);
    void paintSizeLabel(QPainter &painter, const QRect &framed, const QString &text) const;
    void onSelectionUpdated();

    std::optional<LongView> m_long;
    QImage m_dimmed;
    QFont m_labelFont;
    RegionSelector m_selector;
    TargetPicker *m_picker = nullptr;
    // 长截图的缩略图，普通截图时隐藏。
    ScrollPreview *m_preview = nullptr;
    QRect m_decorationBounds;
    // 智能窗口识别的预览框，没有时为空。
    QRect m_previewFrame;
    QString m_previewLabel;
    // 预览框的边框和尺寸标签占用的范围。
    QRegion m_previewDecoration;
};

} // namespace stasis
