#pragma once

#include "annotation/ShapeAnnotation.h"

#include <QGlyphRun>
#include <QTextDocument>

#include <memory>

namespace stasis::annotation {

// 文字，写在一个框里，到框的边缘自动换行。点一下放置的框，宽度跟着内容变；拖出来的框，宽度就是拖动的范围，
// 高度不够时往下长。Style::width 是字号。
// 摆放和输入时，框不超出选区：先往选区里挪，挪到至少能放下几个字还不够时再换行。
class TextAnnotation : public ShapeAnnotation {
public:
    // Style::variant 的取值。用户设置里存的就是这些数字，已有的不能改。
    enum Variant { WithOutline = 0, Plain = 1 };

    TextAnnotation(const Style &style, const QPointF &start);
    TextAnnotation(const TextAnnotation &other);

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<TextAnnotation>(*this); }
    bool equals(const Annotation &other) const override;

    // 内容和换行的位置。输入框直接编辑它，改过以后要调用 layoutIn()。里面的文字是透明的，由 paint() 画。
    QTextDocument &document() { return *m_document; }
    // 文字在截图窗口里的位置，也就是输入框的位置。
    QRect textRect() const;
    // 是不是点一下放置的。
    bool hasAutoWidth() const { return m_autoWidth; }
    bool isBlank() const { return m_document->toPlainText().trimmed().isEmpty(); }
    // pos 是否在框里，或者离它不超过 tolerance。
    bool frameContains(const QPointF &pos, qreal tolerance) const;

    // 松开鼠标，框画好了。拖的宽度放不下一个字时当作点了一下。
    void place(const QRectF &selection);
    // 内容、字体、字号或描边的宽度变了，重新换行和摆放。
    void layoutIn(const QRectF &selection);

    // 点一下也能放置，没有内容的在编辑结束时删除。
    bool isEmpty() const override { return false; }
    // 和图形一样有四角和四边的手柄，但不能旋转。
    QList<Handle> handles() const override;
    // 左右的手柄改变换行的宽度，上下的手柄改变高度，不会小到放不下文字。
    void moveHandle(const Handle &handle, const QPointF &from, const QPointF &to, bool constrained) override;
    void translate(const QPointF &offset) override;
    QRectF bounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;

protected:
    // 每行文字占的矩形。
    QPainterPath area() const override;

private:
    // origin 从文字的左上角算起。
    struct Run {
        QPointF origin;
        QGlyphRun glyphs;
    };

    QRectF frame() const;
    void setFrame(const QRectF &frame);
    void updateFont();
    // 按 width 宽的框换行，返回放得下全部文字的高度。
    qreal wrap(qreal width);
    // 放得下一个字的宽度。
    qreal minWidth() const;
    // 正在用输入法输入、还没上屏的文字也包括在内。
    QList<Run> runs() const;

    std::unique_ptr<QTextDocument> m_document;
    bool m_autoWidth = false;
    // 用户想要的位置和大小。实际的框会为了留在选区里挪动，内容删短后回到这里。
    // 高度是框的最小高度，m_autoWidth 时宽度没有意义。
    QRectF m_wanted;
    // 字形画出来的范围，坐标是截图窗口的逻辑像素。有的字体会画到框外面。
    QRectF m_glyphBounds;
};

} // namespace stasis::annotation
