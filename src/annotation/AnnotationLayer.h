#pragma once

#include "annotation/Annotation.h"

#include <QPointF>

#include <memory>
#include <optional>
#include <vector>

namespace stasis::annotation {

// 一块屏幕上的全部标注，以及画新标注、选中、拖动和删除的过程。与界面控件无关。
// 修改标注的函数返回需要重绘的范围。
class AnnotationLayer {
public:
    // 标注上可以拖动的部位：选中标注的端点，或者标注本身。
    enum class Part { None, Handle, Body };

    // pos 处的部位。标注只显示在 visibleArea 里，在它外面只能点中已选中的标注，因为骨架在外面也显示。
    Part partAt(const QPointF &pos, const QRectF &visibleArea) const;

    // 正在画新标注或拖动已有的标注。dragTo()、setConstrained() 和 finish() 只在这时调用。
    bool isDragging() const { return m_drag != Drag::None; }

    // 从 pos 开始画 annotation，画完后它成为选中的标注。
    QRectF begin(std::unique_ptr<Annotation> annotation, const QPointF &pos);
    // 选中 pos 处的标注并开始拖动。只在 partAt() 不是 None 时调用。
    QRectF press(const QPointF &pos, const QRectF &visibleArea);
    // constrained 表示按住了 Shift，见 Annotation::dragTo()。
    QRectF dragTo(const QPointF &pos, bool constrained);
    // 拖动时鼠标没动，只是按下或松开了 Shift。
    QRectF setConstrained(bool constrained) { return dragTo(m_lastPos, constrained); }
    // 松开鼠标。新画的标注太小时直接丢弃。
    QRectF finish();

    // 选中的标注，没有时为空。正在画的标注也算。
    const Annotation *selected() const { return m_selected; }
    QRectF deselect();
    // 下面两个函数在没有选中的标注时什么也不做。
    QRectF setSelectedStyle(const Style &style);
    QRectF removeSelected();
    void clear();

    // toTarget 把 sRGB 颜色换算到 painter 目标的色彩空间。
    void paint(QPainter &painter, const QColorTransform &toTarget) const;
    // 画选中标注的骨架和端点。正在画新标注时不显示。
    void paintSkeleton(QPainter &painter, const QColor &color) const;

private:
    enum class Drag { None, Draw, Handle, Body };

    std::optional<qsizetype> handleAt(const QPointF &pos) const;
    Annotation *itemAt(const QPointF &pos, const QRectF &visibleArea) const;

    std::vector<std::unique_ptr<Annotation>> m_items;
    Annotation *m_selected = nullptr;
    Drag m_drag = Drag::None;
    // 正在拖动的端点，以及按下时它相对鼠标的位置。
    qsizetype m_handle = 0;
    QPointF m_handleOffset;
    QPointF m_lastPos;
};

} // namespace stasis::annotation
