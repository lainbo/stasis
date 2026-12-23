#include "annotation/TextAnnotation.h"

#include <QAbstractTextDocumentLayout>
#include <QColorTransform>
#include <QImage>
#include <QPainter>
#include <QRawFont>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>

#include <algorithm>
#include <cmath>

namespace stasis::annotation {

namespace {

// 框的四边到文字的距离。
constexpr qreal kPadding = 6;
// 光标在行尾时占的宽度。
constexpr qreal kCaretWidth = 2;
// 点一下放置的框至少这么多个字宽，空的时候也看得出是输入框。
constexpr int kMinAutoCharacters = 3;
// 选区边上剩下的宽度不到这么多个字时，框往选区里挪，不在窄条里一两个字就换行。
constexpr int kComfortableCharacters = 10;

// 在 area 里画文字，paint 用传给它的 painter 画。系统会给正放的文字加粗笔画，转过或翻转过的文字 Qt 按轮廓填充，
// 没有加粗。所以先正着画到图片上，再把图片转过去，粗细才一样。
template <typename Paint> void paintUpright(QPainter &painter, const QRectF &area, const Paint &paint)
{
    const QTransform toDevice = painter.deviceTransform();
    if (toDevice.m11() > 0 && toDevice.m22() > 0) {
        paint(painter);
        return;
    }
    const qreal scaleX = std::hypot(toDevice.m11(), toDevice.m12());
    const qreal scaleY = std::hypot(toDevice.m21(), toDevice.m22());
    const QRect pixels = QTransform::fromScale(scaleX, scaleY).mapRect(area).toAlignedRect();
    QImage upright(pixels.size(), QImage::Format_ARGB32_Premultiplied);
    upright.fill(Qt::transparent);
    QPainter uprightPainter(&upright);
    uprightPainter.setRenderHint(QPainter::Antialiasing);
    uprightPainter.translate(-pixels.topLeft());
    uprightPainter.scale(scaleX, scaleY);
    paint(uprightPainter);
    uprightPainter.end();
    painter.save();
    painter.scale(1 / scaleX, 1 / scaleY);
    painter.drawImage(pixels.topLeft(), upright);
    painter.restore();
}

} // namespace

TextAnnotation::TextAnnotation(const Style &style, const QPointF &start)
    : ShapeAnnotation(style, start)
    , m_document(std::make_unique<QTextDocument>())
{
    m_document->setDocumentMargin(0);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_document->setDefaultTextOption(option);
    // 输入框只画光标和选中的范围，文字由 paint() 画，编辑时和结束后看起来才一样。
    QTextCharFormat transparent;
    transparent.setForeground(Qt::transparent);
    QTextCursor(m_document.get()).setBlockCharFormat(transparent);
    m_document->clearUndoRedoStacks();
}

TextAnnotation::TextAnnotation(const TextAnnotation &other)
    : ShapeAnnotation(other)
    , m_document(other.m_document->clone())
    , m_autoWidth(other.m_autoWidth)
    , m_wanted(other.m_wanted)
    , m_glyphBounds(other.m_glyphBounds)
{
}

bool TextAnnotation::equals(const Annotation &other) const
{
    return ShapeAnnotation::equals(other)
        && m_document->toPlainText() == static_cast<const TextAnnotation &>(other).m_document->toPlainText();
}

QRect TextAnnotation::textRect() const
{
    const QRectF rect = frame().adjusted(kPadding, kPadding, -kPadding, -kPadding);
    return QRect(rect.topLeft().toPoint(), rect.size().toSize());
}

bool TextAnnotation::frameContains(const QPointF &pos, qreal tolerance) const
{
    return frame().adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(pos);
}

void TextAnnotation::place(const QRectF &selection)
{
    updateFont();
    const QRectF drawn = frame();
    m_autoWidth = drawn.width() < minWidth();
    if (m_autoWidth) {
        // 第一行的中线对准点击的位置。
        m_wanted = QRectF(drawn.topLeft() - QPointF(kPadding, wrap(minWidth()) / 2), QSizeF());
    } else {
        // 拖到选区外的部分不要。留在选区里的太窄时保留原来的宽度，由 layoutIn() 往里挪。
        const QRectF inside = drawn & selection;
        const qreal enough = std::min<qreal>(drawn.width(), style().width * kComfortableCharacters);
        m_wanted = inside.width() < enough ? drawn : inside;
    }
    layoutIn(selection);
}

void TextAnnotation::layoutIn(const QRectF &selection)
{
    updateFont();
    // 描边比框的内边距宽时会画到框外面，框要离选区的边远一些。
    const qreal inset = std::max(style().outlineWidth - kPadding, 0.0);
    const QRectF area = selection.adjusted(inset, inset, -inset, -inset);
    const qreal left = std::max(m_wanted.left(), area.left());
    qreal width = m_wanted.width();
    if (m_autoWidth) {
        // 每行的宽度在排版以后才有，size() 会先完成排版。
        m_document->size();
        qreal longest = style().width * kMinAutoCharacters;
        for (QTextBlock block = m_document->begin(); block.isValid(); block = block.next())
            longest = std::max(longest, block.layout()->maximumWidth());
        width = longest + kCaretWidth + kPadding * 2;
    }
    const qreal comfortable = std::min<qreal>(style().width * kComfortableCharacters, area.width());
    width = std::max(std::min(std::ceil(width), std::floor(std::max(area.right() - left, comfortable))), minWidth());
    const qreal height = std::max(wrap(width), m_wanted.height());
    // 比选区还大时对齐选区的左边和上边。
    const qreal x = std::max(std::min(left, area.right() - width), area.left());
    const qreal y = std::max(std::min(m_wanted.top(), area.bottom() - height), area.top());
    setFrame({x, y, width, height});
}

QList<Handle> TextAnnotation::handles() const
{
    QList<Handle> handles = ShapeAnnotation::handles();
    handles.removeIf([](const Handle &handle) { return handle.kind == Handle::Kind::Rotate; });
    return handles;
}

void TextAnnotation::moveHandle(const Handle &handle, const QPointF &, const QPointF &to, bool)
{
    const QPoint side = handleSide(handle.index);
    const QRectF old = frame();
    qreal width = old.width();
    if (side.x() != 0) {
        width = std::max(std::round(side.x() > 0 ? to.x() - old.left() : old.right() - to.x()), minWidth());
        m_autoWidth = false;
    }
    if (side.y() != 0)
        m_wanted.setHeight(std::max(side.y() > 0 ? to.y() - old.top() : old.bottom() - to.y(), 0.0));
    const qreal height = std::max(wrap(width), m_wanted.height());
    m_wanted = QRectF(side.x() < 0 ? old.right() - width : old.left(), side.y() < 0 ? old.bottom() - height : old.top(),
                      width, m_wanted.height());
    setFrame(QRectF(m_wanted.topLeft(), QSizeF(width, height)));
}

void TextAnnotation::translate(const QPointF &offset)
{
    const QRectF moved = frame().translated(offset);
    m_wanted = QRectF(moved.topLeft(), QSizeF(moved.width(), m_wanted.height()));
    setFrame(moved);
}

QRectF TextAnnotation::bounds() const
{
    const qreal margin = style().outlineWidth + kAntialiasMargin;
    return ShapeAnnotation::bounds() | m_glyphBounds.adjusted(-margin, -margin, margin, margin);
}

void TextAnnotation::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    const QList<Run> runs = this->runs();
    const QPointF textOrigin = textRect().topLeft();
    if (style().variant == WithOutline) {
        // 先画完全部描边再画文字，后一个字的描边才不会盖住前一个字。
        QPainterPath path;
        for (const auto &[origin, glyphs] : runs) {
            const QRawFont font = glyphs.rawFont();
            const QList<quint32> indexes = glyphs.glyphIndexes();
            const QList<QPointF> positions = glyphs.positions();
            for (qsizetype i = 0; i < indexes.size(); ++i)
                path.addPath(font.pathForGlyph(indexes[i]).translated(origin + positions[i]));
        }
        // 字形里有极短的线段，坐标相差一点点，拐角就可能从圆的变成平的。以文字的左上角为原点计算，
        // 移动文字、固定在屏幕上以后描边才不变。
        painter.save();
        painter.translate(textOrigin);
        // 描边的一半在字的里面，会被字盖住。
        painter.setPen(QPen(toTarget.map(style().outlineColor), style().outlineWidth * 2, Qt::SolidLine, Qt::RoundCap,
                            Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
        painter.restore();
    }
    paintUpright(painter, bounds(), [&](QPainter &target) {
        target.setPen(toTarget.map(style().color));
        for (const auto &[origin, glyphs] : runs)
            target.drawGlyphRun(textOrigin + origin, glyphs);
    });
}

QPainterPath TextAnnotation::area() const
{
    // 坐标和 box() 一样，原点在框的中心。
    const QPointF textOrigin = box().topLeft() + QPointF(kPadding, kPadding);
    QPainterPath path;
    for (QTextBlock block = m_document->begin(); block.isValid(); block = block.next()) {
        const QPointF origin = textOrigin + m_document->documentLayout()->blockBoundingRect(block).topLeft();
        for (int i = 0; i < block.layout()->lineCount(); ++i)
            path.addRect(block.layout()->lineAt(i).naturalTextRect().translated(origin));
    }
    return path;
}

QRectF TextAnnotation::frame() const
{
    return toCanvas().mapRect(box());
}

void TextAnnotation::setFrame(const QRectF &frame)
{
    setBox(frame);
    m_glyphBounds = {};
    for (const auto &[origin, glyphs] : runs())
        m_glyphBounds |= glyphs.boundingRect().translated(textRect().topLeft() + origin);
}

void TextAnnotation::updateFont()
{
    QFont font;
    if (!style().fontFamily.isEmpty())
        font.setFamily(style().fontFamily);
    font.setPixelSize(style().width);
    if (font != m_document->defaultFont())
        m_document->setDefaultFont(font);
}

qreal TextAnnotation::wrap(qreal width)
{
    m_document->setTextWidth(width - kPadding * 2);
    return std::ceil(m_document->size().height()) + kPadding * 2;
}

qreal TextAnnotation::minWidth() const
{
    return style().width + kCaretWidth + kPadding * 2;
}

QList<TextAnnotation::Run> TextAnnotation::runs() const
{
    QList<Run> runs;
    for (QTextBlock block = m_document->begin(); block.isValid(); block = block.next()) {
        const QPointF origin = m_document->documentLayout()->blockBoundingRect(block).topLeft();
        const QTextLayout *layout = block.layout();
        const auto length = block.length() + layout->preeditAreaText().size();
        for (QGlyphRun &glyphs : layout->glyphRuns(0, int(length))) {
            // 还没上屏的文字有下划线，由输入框画。
            glyphs.setFlags({});
            runs.append({origin, glyphs});
        }
    }
    return runs;
}

} // namespace stasis::annotation
