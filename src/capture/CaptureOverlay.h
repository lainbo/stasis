#pragma once

#include "annotation/AnnotationLayer.h"
#include "annotation/Mosaic.h"
#include "capture/RegionSelector.h"
#include "platform/ScreenCapture.h"

#include <QColorTransform>
#include <QCursor>
#include <QFont>
#include <QImage>
#include <QList>
#include <QWidget>

#include <memory>

class QAction;

namespace stasis {

namespace ui {
class TextEditor;
} // namespace ui

class CaptureToolbar;
class PropertyBar;
class ToolState;

// 盖在一块显示器上的截图窗口：显示定格的画面，处理这块屏幕上的选区和标注。
class CaptureOverlay : public QWidget {
    Q_OBJECT

public:
    // toolbarItems 显示在选区旁的工具栏里（格式见 CaptureToolbar），这些动作的快捷键在这个窗口里始终可用。
    // tools 是所有截图窗口共用的标注工具状态。
    CaptureOverlay(const platform::ScreenFrame &frame, const QList<QList<QAction *>> &toolbarItems, ToolState *tools);
    ~CaptureOverlay() override;

    bool hasSelection() const { return m_selector.hasSelection(); }
    // 清除选区和上面的标注。
    void clearSelection();
    // 删除选中的标注，没有选中的标注时什么也不做。
    void deleteSelectedAnnotation();

    // 选区内的原始像素加上标注，带有显示器的色彩空间，DPI 按屏幕缩放比例设置。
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

    // pos 是否在工具栏或二级菜单上。面板里按钮之间的空白、分隔线和禁用的控件不处理鼠标，
    // 点击会传到这个窗口，不能当成点在截图上。
    bool isOnPanel(const QPointF &pos) const;
    Target targetAt(const QPointF &pos) const;
    QRect toPixels(const QRect &rect) const;
    QRect sizeLabelRect(const QString &text) const;
    QString sizeLabelText() const;
    QRect decorationBounds() const;
    void paintSelection(QPainter &painter, const QRect &dirty);
    // 画 area 里的遮罩和标注。
    void paintAnnotations(QPainter &painter, const QRect &area) const;
    void updateCursor(const QPointF &pos);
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
    CaptureToolbar *m_toolbar = nullptr;
    PropertyBar *m_propertyBar = nullptr;
    // 准星和它的图片。
    QCursor m_drawingCursor;
    QImage m_drawingCursorImage;
    QRect m_decorationBounds;
    // 按下鼠标的位置。
    QPointF m_pressPos;
    // 按下的是选中的文字或者正在画文字的框，松开时开始编辑。
    bool m_editOnRelease = false;
    // 按下之前已经有选中的标注，这时点一下只是取消选中，不放置文字。
    bool m_clickDeselects = false;
    // 滚轮或触摸板还不够调整一级粗细的滚动量。
    int m_wheelRemainder = 0;
};

} // namespace stasis
