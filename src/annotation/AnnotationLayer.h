#pragma once

#include "annotation/Annotation.h"

#include <QList>
#include <QPointF>
#include <QRectF>
#include <QRegion>
#include <QSet>

#include <memory>
#include <optional>
#include <vector>

namespace stasis::annotation {

class Mosaic;
class MosaicStroke;
class NumberAnnotation;
class TextAnnotation;

// 一块屏幕上的全部标注，以及画新标注、选中、拖动、删除和撤销的过程。与界面控件无关。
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
    // 从 pos 开始画 annotation，画完后它成为选中的标注。序号用 nextNumber() 的数字，下一个随之加 1。
    QRectF begin(std::unique_ptr<Annotation> annotation, const QPointF &pos);
    // 加上一个已经画好的标注，不选中它，也不影响正在画的。
    QRectF add(std::unique_ptr<Annotation> annotation);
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
    // 删掉的是序号时，后面和它连着的序号往前补。
    QRectF removeSelected();
    // 删除全部标注和记下的步骤。
    void clear();
    // 换成 other 的标注和步骤，两边都不能有选中的标注。标注由两边共用，修改时才复制，不影响 other。
    void replaceWith(const AnnotationLayer &other);

    // 所有聚光灯共用的遮罩的深浅，见 kMaxDimming。
    int dimming() const { return m_dimming; }
    void setDimming(int dimming) { m_dimming = dimming; }
    // 下一个序号的数字，跟着放置、删除、撤销和重做变。
    int nextNumber() const { return m_nextNumber; }
    // 用户改了下一个序号。这不算一步，但是撤销之后放的序号时要退回到这个数字。
    void setNextNumber(int number);
    // pos 处有没有矩形的马赛克。
    bool hasMosaicAt(const QPointF &pos) const;
    // 盖住的地方还没有识别过文字的像素马赛克，包括笔迹。
    QList<const Mosaic *> unreadMosaics() const;

    // 画面里每行文字的范围，跟着画面变，清空标注时一起清空。没有识别过文字时为空。
    void setTextLines(const QList<QRectF> &lines) { m_textLines = lines; }
    // pos 处那行文字的范围，没有时为空。
    std::optional<QRectF> textLineAt(const QPointF &pos) const;
    // 清空或者换过标注，或者画面移动、翻转、旋转或缩放过，就会变。变了以后，之前算好的坐标不能再用。
    // 不同的标注层也不会有相同的值。
    int canvasVersion() const { return m_canvasVersion; }

    // 有没有聚光灯。有的时候显示遮罩。
    bool hasMask() const;

    // 把上次记下之后的改动记成一步，可以撤销。没有改动，或者选中的文字还没有内容时不记。返回有没有记下。
    // merged 表示和上一步合成一步。拖动时不能调用。
    bool record(bool merged = false);
    // 有没有可以撤销的，包括还没有记下的改动。
    bool canUndo() const { return m_current > 0 || hasChanged(); }
    bool canRedo() const { return m_current + 1 < m_history.size() && !hasChanged(); }
    // 回到上一步或者下一步，不选中标注。只在改动都记下了，并且有上一步或下一步时调用。
    QRectF undo() { return restore(m_current - 1); }
    QRectF redo() { return restore(m_current + 1); }

    // 截图画面的左上角变了，全部标注跟着移动，留在原来的内容上。记下的每一步也一样。
    void translate(const QPointF &offset);
    // 画面翻转、旋转或缩放了，全部标注跟着变，记下的每一步也一样。
    void transform(const QTransform &change);
    // 选中标注的骨架和手柄可以按住的范围，没有选中时为空。
    QRegion handleArea() const;

    // 在 area 里画遮罩，聚光灯的范围除外。没有聚光灯时什么也不画。
    // 遮罩只压暗截图，要在 paint() 之前画。
    void paintMask(QPainter &painter, const QRectF &area) const;
    // toTarget 把 sRGB 颜色换算到 painter 目标的色彩空间。
    void paint(QPainter &painter, const QColorTransform &toTarget) const;
    // 画选中标注的骨架和手柄。正在画新标注时不显示，文字除外：它还没有内容，只有框能看。
    void paintSkeleton(QPainter &painter, const QColor &color) const;

private:
    enum class Drag { None, Draw, Stroke, Handle, Body };
    // 按从下到上的顺序排列。聚光灯都排在其他标注前面。
    using Items = std::vector<std::shared_ptr<Paintable>>;

    // 一步操作之后的全部标注。
    struct State {
        Items items;
        int dimming = 0;
        int nextNumber = 1;
    };

    Annotation *itemAt(const QPointF &pos, const QRectF &visibleArea) const;
    // removed 要删掉了，它后面和它连着的序号都减 1。中途改过开始数字的地方断开，之后的不变。返回需要重绘的范围。
    QRectF closeNumberGap(const NumberAnnotation &removed);
    // 现在的标注和最近记下的一步不同。
    bool hasChanged() const;
    QRectF restore(size_t index);
    // 现在的标注和记下的每一步里的标注，共用的只算一次。
    QSet<Paintable *> allItems() const;
    static int newVersion();

    // 没有改过的标注和记下的步骤共用。选中的标注可以修改，总是单独的一份。
    Items m_items;
    int m_dimming = 0;
    int m_nextNumber = 1;
    // 第一个是没有标注的时候，后面依次是每一步。
    std::vector<State> m_history = std::vector<State>(1);
    // 现在是第几步，后面的是撤销掉的。
    size_t m_current = 0;
    QList<QRectF> m_textLines;
    int m_canvasVersion = newVersion();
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
