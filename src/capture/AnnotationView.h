#pragma once

#include "annotation/AnnotationLayer.h"
#include "annotation/Mosaic.h"
#include "ui/WheelSteps.h"

#include <QColorTransform>
#include <QCursor>
#include <QFuture>
#include <QImage>
#include <QList>
#include <QTimer>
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
class ToolState;

// 可以在图片上画标注的窗口：标注的绘制和鼠标、键盘操作，以及工具栏和二级菜单。
// 截图窗口和贴图都从它派生，标注功能改在这里，两边同时生效。
// 图片放在窗口的哪里、鼠标不操作标注时做什么，由派生类决定。
class AnnotationView : public QWidget {
    Q_OBJECT

public:
    ~AnnotationView() override;

protected:
    // 按下鼠标时操作的对象。Canvas 是其余的地方：选了标注工具就画新标注，否则交给派生类。
    enum class Target { AnnotationHandle, AnnotationBody, FrameEdge, Canvas };
    // 工具栏和二级菜单的位置，全局坐标。二级菜单没有打开时为空。
    struct PanelPlaces {
        QRect toolbar;
        QRect menu;
    };

    // image 的缩放比例就是所在显示器的。windowType 是窗口的类型，窗口总是没有边框，显示在其他窗口上面。
    AnnotationView(const QImage &image, ToolState *tools, Qt::WindowFlags windowType);

    // 工具栏显示 items，格式见 CaptureToolbar。标注工具、撤销和重做没有显示时，快捷键在这个窗口里也能用。
    // 只在构造时调用一次。
    void setToolbarItems(const QList<QList<QAction *>> &items);

    // 窗口里显示图片的范围，没有时为空。跨屏的选区有一部分在窗口外面。
    virtual QRect frame() const = 0;
    // 会被导出的画面在画布上的范围。只有长截图时和看得见的画面不同。
    virtual QRectF exportedArea() const = 0;
    // 画布的原点在窗口里的位置。标注的坐标都是画布上的。
    virtual QPointF canvasOffset() const = 0;
    // 图片的左上角在画布上的位置。
    virtual QPoint imagePosition() const { return {}; }
    // 会被导出的画面，画上 annotations。
    virtual QImage exportedImage(const annotation::AnnotationLayer &annotations) const;
    // 现在拿着这些标注的窗口。跨屏的选区可以交给另一块屏幕的窗口处理。
    virtual AnnotationView *annotationHolder() { return this; }
    // 画布上的 area 变了，重绘显示着它的窗口。
    virtual void updateCanvas(const QRectF &area);
    // pos 是否在图片范围的边上，在那里拖动时调整范围，不画标注。
    virtual bool isFrameEdge(const QPoint &pos) const = 0;
    // 没有选工具，鼠标也不在标注上时的指针。pos 是画布上的位置。
    virtual QCursor frameCursor(const QPoint &pos) const = 0;
    // 没有操作标注的鼠标左键事件。dragFrame() 返回是否正在拖动。
    virtual void pressFrame(QMouseEvent *event) = 0;
    virtual bool dragFrame(QMouseEvent *event) = 0;
    virtual void releaseFrame(QMouseEvent *event) = 0;
    // 选中的标注或者它的手柄变了，并且没有在拖动。
    virtual void handlesChanged() { }
    // 显示、隐藏或重新摆放工具栏和二级菜单。
    virtual void updatePanels() = 0;
    // 可以放工具栏和二级菜单的地方，全局坐标。
    virtual QRect panelArea() const = 0;
    // 现在要显示在工具栏下面的二级菜单，没有时为空。
    virtual QWidget *openMenu() const;

    bool eventFilter(QObject *object, QEvent *event) override;
    bool event(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;

    // 看得见的画面在画布上的范围。
    QRectF visibleArea() const { return QRectF(frame()).translated(-canvasOffset()); }
    // 从 m_pressPos 到 event 只移动了几个像素，可能是点击时手抖。用按键移动的不算。
    bool isJitter(const QMouseEvent *event) const;
    virtual Target targetAt(const QPointF &pos) const;
    // 工具栏和二级菜单放在哪里。用户拖动过工具栏时放在拖到的地方，没有时放在 framed 旁边。framed 是全局坐标。
    PanelPlaces panelPlaces(const QRect &framed) const;
    void placePanels(const PanelPlaces &places);
    void hidePanels();
    // windowPos 是鼠标在窗口里的位置。
    void updateCursor(const QPointF &windowPos);
    // 从逻辑像素换算到图片的像素。
    QRect toPixels(const QRectF &rect) const;
    // 画布上的 area 在图片里的像素。
    QRect imagePixels(const QRectF &area) const;
    // 图片的 pixels 范围画上 annotations，pixels 是图片的像素。
    QImage annotatedImage(const QRect &pixels, const annotation::AnnotationLayer &annotations) const;
    // 在 image 上画 annotations，start 是它的左上角在画布上的位置。
    void annotate(QImage &image, const QPointF &start, const annotation::AnnotationLayer &annotations) const;
    // 画 annotations 在画布的 area 里的遮罩和标注。
    void paintAnnotations(QPainter &painter, const QRect &area, const annotation::AnnotationLayer &annotations) const;
    // 画选中标注的骨架和手柄。骨架在图片外也显示，标注的端点落在外面时仍然可以拖动。
    void paintSkeleton(QPainter &painter, const annotation::AnnotationLayer &annotations) const;
    // 结束编辑，取消选中，收起工具。
    void finishAnnotating();
    // 删除全部标注，不能撤销。
    void clearAnnotations();
    // 换成另一张图片和画在上面的标注。调用之前要用 finishAnnotating() 结束现在的编辑。
    void replacePicture(const QImage &image, const std::shared_ptr<annotation::MosaicTextures> &textures,
                        const annotation::AnnotationLayer &annotations);
    // 和 other 互换画布上的标注，包括选中的标注、撤销的步骤和纹理。两边都不能在编辑文字。
    void swapAnnotations(AnnotationView *other);
    // 画布上 area 里的标注变了。没有在拖动时，把改动记成可以撤销的一步。
    // 重绘这个范围，正在编辑的文字、手柄和工具栏跟着更新。
    void updateAnnotations(const QRectF &area);
    // 等像素马赛克盖住的文字都识别完，导出图片之前调用。
    void finishReading() const;
    // 结束编辑，文字仍然选中，没有内容的删掉。没有在编辑时什么也不做。取消选中或删除正在编辑的文字之前都要先调用。
    void finishEditing();
    // 正在编辑文字。
    bool isEditing() const;

    QImage m_image;
    // 新画的马赛克用的纹理。
    std::shared_ptr<annotation::MosaicTextures> m_textures;
    annotation::AnnotationLayer m_annotations;
    ToolState *m_tools = nullptr;
    CaptureToolbar *m_toolbar = nullptr;
    PropertyBar *m_propertyBar = nullptr;
    // 用户把工具栏拖到了哪里，全局坐标，可能超出屏幕。没有拖动过时为空。
    std::optional<QPoint> m_toolbarPosition;
    bool m_draggingToolbar = false;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    // 按下鼠标时在画布上的位置。
    QPointF m_pressPos;
    ui::WheelSteps m_wheel;

private:
    // 像素马赛克盖住的一块画面和里面的文字，坐标是 textures 的画布上的。
    struct CoveredText {
        std::shared_ptr<annotation::MosaicTextures> textures;
        // 画面换过以后，识别的结果不能再用。
        int version;
        QRect area;
        QList<QRect> lines;
    };

    // 窗口里的 pos 是否在工具栏、二级菜单这些盖在图片上面的控件上。
    bool isOnPanel(const QPointF &pos) const;
    // 删除选中的标注，没有选中的标注时什么也不做。
    void deleteSelectedAnnotation();
    // 识别会被导出的画面，给里面的隐私信息打码。识别时可以继续操作。
    void startSmartMosaic();
    // 给 pos 处的那行文字打码并选中，没有识别出文字时什么也不做。
    void coverTextLine(const QPointF &pos);
    // 识别像素马赛克盖住的文字，方块换成随机的颜色。识别时可以继续操作。
    void startReading();
    // 在后台识别 mosaics 盖住的文字。
    static QFuture<QList<CoveredText>> readCovered(const QList<const annotation::Mosaic *> &mosaics);
    // 识别的结果交给纹理。
    static void showCovered(const QList<CoveredText> &texts);
    // 用现在的样式盖住 area 的马赛克。
    std::unique_ptr<annotation::Annotation> createMosaic(const annotation::Style &style, const QRectF &area) const;
    QCursor handleCursor(const annotation::Handle &handle) const;
    void showDrawingCursor();
    // 开始编辑选中的文字，已经在编辑时什么也不做。
    void startEditing();
    // 正在编辑文字时，先撤销和重做输入的内容，没有了再撤销和重做标注的步骤。
    void undo();
    void redo();
    // 标注回到了另一步，遮罩的深浅和鼠标指针跟着变。
    void showRestored(const QRectF &area);
    // 和 updateAnnotations() 一样，但是不记成一步。
    void refreshAnnotations(const QRectF &area);
    // 样式或遮罩的深浅变了。连续的调整记成一步。
    void recordAdjustment();
    // 工具栏连同二级菜单的大小。
    QSize panelsSize() const;
    void onToolChanged();
    void onStyleChanged();
    // 显示 menu，收起另外的二级菜单。为空时都收起。
    void showMenu(QWidget *menu);

    // 正在显示的二级菜单，没有时为空。
    QWidget *m_shownMenu = nullptr;
    // 按在面板上、还没有松开的鼠标键。
    Qt::MouseButtons m_pressedOnPanel;
    qreal m_displayScale = 1;
    // 把 sRGB 颜色换算到图片的色彩空间，也就是所在显示器的色彩空间。
    QColorTransform m_toDisplay;
    // 编辑文字的输入框。它用着标注里的文档，所以要先于 m_annotations 销毁。
    std::unique_ptr<ui::TextEditor> m_editor;
    // 正在识别像素马赛克盖住的文字。
    QFuture<QList<CoveredText>> m_reading;
    // 运行时，样式接着变算同一步。
    QTimer m_adjusting;
    // 准星和它的图片。
    QCursor m_drawingCursor;
    QImage m_drawingCursorImage;
    // 按下的是选中的文字或者正在画文字的框，松开时开始编辑。
    bool m_editOnRelease = false;
    // 按下之前已经有选中的标注，这时点一下只是取消选中，不放置文字。
    bool m_clickDeselects = false;
};

} // namespace stasis
