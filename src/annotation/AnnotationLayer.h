#pragma once

#include "annotation/Annotation.h"

#include <memory>
#include <vector>

namespace stasis::annotation {

// 一块屏幕上的全部标注，以及画新标注、调整刚画的标注的过程。与界面控件无关。
// 修改标注的函数返回需要重绘的范围。
class AnnotationLayer {
public:
    bool isDrawing() const { return m_drawing; }

    // 开始画 annotation，它成为当前标注。dragTo() 和 finish() 只在 isDrawing() 时调用。
    QRectF begin(std::unique_ptr<Annotation> annotation);
    QRectF dragTo(const QPointF &pos);
    // 松开鼠标。太小的标注直接丢弃。
    QRectF finish();

    // 当前标注（正在画或刚画好的那个）改用 width 粗细；没有当前标注时什么也不做。
    QRectF setCurrentWidth(int width);
    // 之后的粗细调整不再作用于刚画的标注。
    void releaseCurrent() { m_current = nullptr; }
    void clear();

    // toTarget 把 sRGB 颜色换算到 painter 目标的色彩空间。
    void paint(QPainter &painter, const QColorTransform &toTarget) const;

private:
    std::vector<std::unique_ptr<Annotation>> m_items;
    Annotation *m_current = nullptr;
    bool m_drawing = false;
};

} // namespace stasis::annotation
