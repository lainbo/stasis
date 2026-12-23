#include "annotation/NumberAnnotation.h"

#include <QColorTransform>
#include <QFont>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <utility>

namespace stasis::annotation {

namespace {

// 下面几个长度都是字号的倍数。底色的高度、数字左右两边一共留出的空白、线条的粗细、双圈之间的空隙、方形的圆角。
constexpr qreal kBadgeHeight = 1.65;
constexpr qreal kTextPadding = 0.4;
constexpr qreal kLineWidth = 0.13;
constexpr qreal kRingGap = 0.11;
constexpr qreal kSquareRadius = 0.25;

// 灰度超过这个值的颜色上面，黑字比白字清楚。
constexpr int kLightGray = 186;

QString romanText(int number)
{
    static constexpr std::array<std::pair<int, const char *>, 13> kSymbols{{{1000, "M"},
                                                                            {900, "CM"},
                                                                            {500, "D"},
                                                                            {400, "CD"},
                                                                            {100, "C"},
                                                                            {90, "XC"},
                                                                            {50, "L"},
                                                                            {40, "XL"},
                                                                            {10, "X"},
                                                                            {9, "IX"},
                                                                            {5, "V"},
                                                                            {4, "IV"},
                                                                            {1, "I"}}};
    QString text;
    for (const auto &[value, symbol] : kSymbols) {
        for (; number >= value; number -= value)
            text += QLatin1String(symbol);
    }
    return text;
}

// 26 以后是 aa、ab，和表格的列名一样。
QString letterText(int number, char first)
{
    QString text;
    for (; number > 0; number = (number - 1) / 26)
        text.prepend(QLatin1Char(char(first + (number - 1) % 26)));
    return text;
}

QString chineseText(int number)
{
    static constexpr std::array<char16_t, 10> kDigits{u'零', u'一', u'二', u'三', u'四',
                                                      u'五', u'六', u'七', u'八', u'九'};
    static constexpr std::array<std::pair<int, char16_t>, 4> kUnits{{{1000, u'千'}, {100, u'百'}, {10, u'十'}, {1, 0}}};
    if (number == 0)
        return QChar(kDigits[0]);
    // 十到十九不写成“一十”。
    const bool teens = number >= 10 && number < 20;
    QString text;
    // 中间空了一位或几位，后面还有数字时写一个零。
    bool skipped = false;
    for (const auto &[value, unit] : kUnits) {
        const int digit = number / value;
        number %= value;
        if (digit == 0) {
            skipped = !text.isEmpty();
            continue;
        }
        if (std::exchange(skipped, false))
            text += QChar(kDigits[0]);
        text += QChar(kDigits[digit]);
        if (value > 1)
            text += QChar(unit);
    }
    return teens ? text.sliced(1) : text;
}

// 写在 color 上面看得清的颜色。
QColor contrastTo(const QColor &color)
{
    return qGray(color.rgb()) > kLightGray ? Qt::black : Qt::white;
}

} // namespace

QString numberText(int number, Numbering numbering)
{
    if (numbering == Numbering::Chinese)
        return chineseText(number);
    if (numbering == Numbering::Arabic || number == 0)
        return QString::number(number);
    if (numbering == Numbering::Roman)
        return romanText(number);
    return letterText(number, numbering == Numbering::LowerLetters ? 'a' : 'A');
}

bool NumberAnnotation::equals(const Annotation &other) const
{
    if (!Annotation::equals(other))
        return false;
    const auto &number = static_cast<const NumberAnnotation &>(other);
    return m_center == number.m_center && m_number == number.m_number;
}

QPolygonF NumberAnnotation::skeleton() const
{
    return QPolygonF(outline().translated(m_center));
}

bool NumberAnnotation::contains(const QPointF &pos, qreal tolerance) const
{
    const QPointF margin(tolerance, tolerance);
    return outline().translated(m_center).intersects(QRectF(pos - margin, pos + margin));
}

QRectF NumberAnnotation::bounds() const
{
    return outline().translated(m_center).adjusted(-kAntialiasMargin, -kAntialiasMargin, kAntialiasMargin,
                                                   kAntialiasMargin);
}

void NumberAnnotation::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    const QColor color = toTarget.map(style().color);
    const QColor contrast = toTarget.map(contrastTo(style().color));
    const qreal lineWidth = style().width * kLineWidth;
    const qreal gap = style().width * kRingGap;
    const int variant = style().variant;
    const bool inkOnly = variant == Plain || variant == Outlined;
    painter.save();
    painter.translate(m_center);
    painter.setPen(Qt::NoPen);
    if (variant == Ringed) {
        painter.fillPath(badgePath(gap + lineWidth), color);
        painter.fillPath(badgePath(gap), contrast);
    }
    if (variant != Plain)
        painter.fillPath(badgePath(0), color);
    if (variant == Outlined)
        painter.fillPath(badgePath(-lineWidth), contrast);
    painter.fillPath(glyphs(), inkOnly ? color : contrast);
    painter.restore();
}

QPainterPath NumberAnnotation::glyphs() const
{
    QFont font;
    font.setPixelSize(style().width);
    font.setWeight(QFont::DemiBold);
    QPainterPath path;
    // 字形的几笔可能重叠，重叠的地方也要填满。
    path.setFillRule(Qt::WindingFill);
    path.addText({}, font, numberText(m_number, Numbering(style().numbering)));
    return path.translated(-path.boundingRect().center());
}

QRectF NumberAnnotation::badge() const
{
    // 空心样式的线条画在底色里面，左右两边要多留出它的粗细。
    const qreal padding = kTextPadding + (style().variant == Outlined ? kLineWidth * 2 : 0);
    // 取整后方形的上下两边正好落在像素上，不发虚。
    const qreal height = std::round(style().width * kBadgeHeight);
    const qreal width = std::max(glyphs().boundingRect().width() + style().width * padding, height);
    return {-width / 2, -height / 2, width, height};
}

QRectF NumberAnnotation::outline() const
{
    const qreal margin = style().variant == Ringed ? style().width * (kRingGap + kLineWidth) : 0;
    return badge().adjusted(-margin, -margin, margin, margin);
}

QPainterPath NumberAnnotation::badgePath(qreal margin) const
{
    const QRectF rect = badge().adjusted(-margin, -margin, margin, margin);
    const qreal radius = style().variant == Square ? style().width * kSquareRadius : rect.height() / 2;
    QPainterPath path;
    path.addRoundedRect(rect, radius, radius);
    return path;
}

} // namespace stasis::annotation
