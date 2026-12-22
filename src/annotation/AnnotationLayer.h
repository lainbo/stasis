#pragma once

#include "annotation/Annotation.h"

#include <QPointF>
#include <QRegion>

#include <memory>
#include <optional>
#include <vector>

namespace stasis::annotation {

class MosaicStroke;
class TextAnnotation;

// 一块屏幕上的全部标注，以及画新标注、选中、拖动和删除的过程。与界面控件无关。
// 修改标注的函数返回需要重绘的范围。参数和返回值的坐标都是现在画面的逻辑像素。
class AnnotationLayer {
public:
    // 一个标注也没有，正在画的和正在写的文字也算标注。
    bool isEmpty() const { return m_items.empty(); }
    // pos 处可以拖动的手柄。只有选中的标注有手柄。
    std::optional<Handle> handleAt(const QPointF &pos) const;
    // pos 处有没有标注。标注只显示在 visibleArea 里，在它外面只能点中已选中的标注，因为骨架在外面也显示。
    bool hasItemAt(const QPointF &pos, const QRectF &visibleArea) const { return itemAt(pos, visibleArea); }

    // pos 处是不是选中的标注。
    bool isSelectedAt(const QPointF &pos, const QRectF &visibleArea) const
    {
        return m_selected && itemAt(pos, visibleArea) == m_selected;
    }

    // 是不是正在用聚光灯工具。用的时候，亮的地方都能拖动聚光灯。
    void setSpotlightActive(bool active) { m_spotlightActive = active; }

    // 正在画新标注或拖动已有的标注。dragTo()、setConstrained() 和 finish() 只在这时调用。
    bool isDragging() const { return m_drag != Drag::None; }
    // 正在画新标注，不包括画笔。
    bool isDrawing() const { return m_drag == Drag::Draw; }
    // 正在拖动的 Rotate 手柄，位置和方向是转过之后的。没有在旋转时返回空。
    std::optional<Handle> rotatingHandle() const;

    // 按下画笔先画一个点，后续拖动追加路径，松开不选中。
    QRectF beginStroke(std::unique_ptr<MosaicStroke> stroke, const QPointF &pos);
    // 从 pos 开始画 annotation，画完后它成为选中的标注。
    QRectF begin(std::unique_ptr<Annotation> annotation, const QPointF &pos);
    // 开始拖动 pos 处的手柄；没有手柄时选中这里的标注并开始拖动。只在两者有其一时调用。
    QRectF press(const QPointF &pos, const QRectF &visibleArea);
    // constrained 表示按住了 Shift，见 Annotation::dragTo()。
    QRectF dragTo(const QPointF &pos, bool constrained);
    // 拖动时鼠标没动，只是按下或松开了 Shift。
    QRectF setConstrained(bool constrained) { return dragTo(m_lastPos, constrained); }
    // 松开鼠标。新画的标注太小时直接丢弃。文字的框要放在 visibleArea 里。
    QRectF finish(const QRectF &visibleArea);

    // 选中的标注，没有时为空。正在画的标注也算。
    const Annotation *selected() const { return m_selected; }
    // 选中的文字，选中的是别的标注或者没有选中时为空。
    TextAnnotation *selectedText() const;
    // 选中的文字内容变了，在 visibleArea 里重新换行和摆放。
    QRectF layoutSelectedText(const QRectF &visibleArea);
    QRectF deselect();
    // 下面两个函数在没有选中的标注时什么也不做。字体、字号或描边宽度变了的文字在 visibleArea 里重新摆放。
    QRectF setSelectedStyle(const Style &style, const QRectF &visibleArea);
    QRectF removeSelected();
    void clear();
    // 截图画面的左上角变了，全部标注跟着移动，留在原来的内容上。
    void translate(const QPointF &offset);
    // 画面翻转、旋转或缩放了，全部标注跟着变。
    void transform(const QTransform &change);
    // 选中标注的骨架和手柄可以按住的范围，没有选中时为空。
    QRegion handleArea() const;

    // 在 area 里画遮罩，聚光灯的范围除外。没有聚光灯时什么也不画。
    // dimming 是遮罩的深浅，见 kMaxDimming。遮罩只压暗截图，要在 paint() 之前画。
    void paintMask(QPainter &painter, const QRectF &area, int dimming) const;
    // toTarget 把 sRGB 颜色换算到 painter 目标的色彩空间。
    void paint(QPainter &painter, const QColorTransform &toTarget) const;
    // 画选中标注的骨架和手柄。正在画新标注时不显示，文字除外：它还没有内容，只有框能看。
    void paintSkeleton(QPainter &painter, const QColor &color) const;

private:
    enum class Drag { None, Draw, Stroke, Handle, Body };

    Annotation *itemAt(const QPointF &pos, const QRectF &visibleArea) const;
    // 有没有聚光灯。有的时候显示遮罩。
    bool hasMask() const;

    // 按从下到上的顺序排列。聚光灯都排在其他标注前面。
    std::vector<std::unique_ptr<Paintable>> m_items;
    MosaicStroke *m_stroke = nullptr;
    bool m_spotlightActive = false;
    Annotation *m_selected = nullptr;
    Drag m_drag = Drag::None;
    // 正在拖动的手柄，以及按下时它相对鼠标的位置。
    Handle m_handle{};
    QPointF m_handleOffset;
    QPointF m_lastPos;
};

} // namespace stasis::annotation
