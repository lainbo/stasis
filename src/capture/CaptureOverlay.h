#pragma once

#include "annotation/AnnotationLayer.h"
#include "annotation/Mosaic.h"
#include "capture/RegionSelector.h"
#include "capture/ScrollCapture.h"
#include "platform/ScreenCapture.h"

#include <QColorTransform>
#include <QCursor>
#include <QFont>
#include <QImage>
#include <QList>
#include <QRegion>
#include <QString>
#include <QWidget>

#include <memory>
#include <optional>

class QAction;

namespace stasis {

namespace ui {
class TextEditor;
} // namespace ui

class CaptureToolbar;
class PropertyBar;
class ScrollPreview;
class TargetPicker;
class ToolState;

// 盖在一块显示器上的截图窗口：显示定格的画面，处理这块屏幕上的选区和标注。
// 长截图停下来以后，选区里显示长图的一部分，可以翻看，标注画在长图上。
class CaptureOverlay : public QWidget {
    Q_OBJECT

public:
    // toolbarItems 显示在选区旁的工具栏里（格式见 CaptureToolbar），这些动作的快捷键在这个窗口里始终可用。
    // tools 是所有截图窗口共用的标注工具状态，picker 是共用的智能窗口识别。
    CaptureOverlay(const platform::ScreenFrame &frame, const QList<QList<QAction *>> &toolbarItems, ToolState *tools,
                   TargetPicker *picker);
    ~CaptureOverlay() override;

    bool hasSelection() const { return m_selector.hasSelection(); }
    QRect selection() const { return m_selector.rect(); }
    // 一个逻辑像素对应几个截图的像素。
    qreal imageScale() const { return m_image.devicePixelRatio(); }
    // 清除选区和上面的标注。
    void clearSelection();
    // 删除选中的标注，没有选中的标注时什么也不做。
    void deleteSelectedAnnotation();

    // 换成长截图，之前画的标注留在原来的内容上。选区从此固定。
    void showLongImage(const LongImage &image);

    // 选区内的原始像素加上标注，带有显示器的色彩空间，DPI 按屏幕缩放比例设置。长截图返回整张长图。
    QImage selectedImage() const;

signals:
    void selectionStarted();
    void selectionChanged();
    // 双击选区。
    void confirmRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;

private:
    // 按下鼠标时操作的对象。Canvas 是其余的地方：选了标注工具就画新标注，否则移动选区或重新框选。
    enum class Target { AnnotationHandle, AnnotationBody, SelectionEdge, Canvas };

    // 长截图的显示状态。
    struct LongView {
        Qt::Orientation direction;
        std::shared_ptr<const ScrollStitcher> stitcher;
        // 长图的左上角在内容里的位置，见 LongImage::origin。
        QPointF origin;
        // 选区里显示的内容从长图的哪里开始，单位是逻辑像素。
        int start;
    };

    // 截图画面的左上角在窗口里的位置。普通截图铺满窗口，长图随着翻看移动。
    // 标注的坐标都从截图画面的左上角算起。
    QPoint imageOffset() const;
    // 选区里看得见的画面，和会被导出的画面。只有长截图时两者不同。
    QRect visibleArea() const { return m_selector.rect().translated(-imageOffset()); }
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

    // pos 是否在工具栏或二级菜单上。面板里按钮之间的空白、分隔线和禁用的控件不处理鼠标，
    // 点击会传到这个窗口，不能当成点在截图上。
    bool isOnPanel(const QPointF &pos) const;
    Target targetAt(const QPointF &pos) const;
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
    // 画 area 里的遮罩和标注。坐标从截图画面的左上角算起。
    void paintAnnotations(QPainter &painter, const QRect &area) const;
    // 滚轮或触摸板这次滚了几格，向上是正数。触摸板每滑动 touchpadPixels 像素算一格，不够一格的留到下次。
    int wheelSteps(const QWheelEvent *event, int touchpadPixels);
    // windowPos 是鼠标在窗口里的位置。
    void updateCursor(const QPointF &windowPos);
    QCursor handleCursor(const annotation::Handle &handle) const;
    void showDrawingCursor();
    // 开始编辑选中的文字，已经在编辑时什么也不做。
    void startEditing();
    // 结束编辑，文字仍然选中，没有内容的删掉。没有在编辑时什么也不做。取消选中或删除正在编辑的文字之前都要先调用。
    void finishEditing();
    void updatePanels();
    void updateAnnotations(const QRectF &area);
    void onSelectionUpdated();
    void onToolChanged();
    void onStyleChanged();

    QImage m_image;
    std::optional<LongView> m_long;
    QImage m_dimmed;
    QFont m_labelFont;
    // 把 sRGB 颜色换算到这块显示器的色彩空间，也就是截图画面的色彩空间。
    QColorTransform m_toDisplay;
    RegionSelector m_selector;
    annotation::MosaicTextures m_textures;
    annotation::AnnotationLayer m_annotations;
    // 编辑文字的输入框。它用着标注里的文档，所以要先于 m_annotations 销毁。
    std::unique_ptr<ui::TextEditor> m_editor;
    ToolState *m_tools = nullptr;
    TargetPicker *m_picker = nullptr;
    CaptureToolbar *m_toolbar = nullptr;
    PropertyBar *m_propertyBar = nullptr;
    // 长截图的缩略图，普通截图时隐藏。
    ScrollPreview *m_preview = nullptr;
    // 准星和它的图片。
    QCursor m_drawingCursor;
    QImage m_drawingCursorImage;
    QRect m_decorationBounds;
    // 智能窗口识别的预览框，没有时为空。
    QRect m_previewFrame;
    QString m_previewLabel;
    // 预览框的边框和尺寸标签占用的范围。
    QRegion m_previewDecoration;
    // 按下鼠标的位置。
    QPointF m_pressPos;
    // 按下的是选中的文字或者正在画文字的框，松开时开始编辑。
    bool m_editOnRelease = false;
    // 按下之前已经有选中的标注，这时点一下只是取消选中，不放置文字。
    bool m_clickDeselects = false;
    // 滚轮或触摸板还不够一格的滚动量。
    int m_wheelRemainder = 0;
};

} // namespace stasis
