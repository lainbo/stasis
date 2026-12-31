#include "ui/Style.h"

#include "ui/Appearance.h"
#include "ui/Colors.h"
#include "ui/Motion.h"

#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QProxyStyle>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QStyleOption>

#include <algorithm>

namespace stasis::ui {

namespace {

constexpr int kControlHeight = 28;
constexpr int kButtonPadding = 14;
constexpr int kFieldPadding = 8;
constexpr int kHoverDuration = 140;
constexpr qreal kFocusWidth = 2;

// 数量两边加号和减号的宽度。
constexpr int kStepWidth = 30;
constexpr qreal kStepSize = 9;

constexpr int kCheckSize = 16;
constexpr qreal kCheckRadius = 4.5;
constexpr int kCheckSpacing = 7;

constexpr int kComboPadding = 12;
constexpr int kComboArrowWidth = 28;

constexpr int kProgressHeight = 20;
constexpr qreal kGrooveHeight = 6;
// 长条和右边的百分比之间的距离。
constexpr int kProgressSpacing = 12;

constexpr qreal kCardRadius = 11;

constexpr int kScrollBarWidth = 12;
constexpr qreal kScrollHandleWidth = 6;
constexpr int kMinScrollHandle = 28;

constexpr auto kHoverName = "stasisHover";

// 鼠标移进移出控件时，底色慢慢变化。
class Hover : public QObject {
public:
    explicit Hover(QWidget *widget)
        : QObject(widget)
        , m_motion(widget, 0.0)
    {
        setObjectName(kHoverName);
        widget->installEventFilter(this);
    }

    // 鼠标不在 widget 上时是 0，在上面时是 1。
    static qreal of(const QWidget *widget)
    {
        return static_cast<const Hover *>(widget->findChild<QObject *>(kHoverName, Qt::FindDirectChildrenOnly))
            ->m_motion.value();
    }

    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Enter)
            m_motion.play(1.0, kHoverDuration, ease());
        else if (event->type() == QEvent::Leave)
            m_motion.play(0.0, kHoverDuration, ease());
        return false;
    }

private:
    Motion m_motion;
};

QPen roundPen(const QColor &color, qreal width)
{
    return {color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};
}

// 画控件的底色，再按鼠标的状态盖一层 shade。
void drawControlShape(QPainter *painter, const QStyleOption *option, const QColor &color, const QColor &shade,
                      const QWidget *widget)
{
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(option->rect, kWindowControlRadius, kWindowControlRadius);
    if (!option->state.testFlag(QStyle::State_Enabled))
        return;
    const bool isPressed = option->state.testFlag(QStyle::State_Sunken);
    painter->setBrush(withOpacity(shade, isPressed ? kWindowPressedOpacity : kWindowHoverOpacity * Hover::of(widget)));
    painter->drawRoundedRect(option->rect, kWindowControlRadius, kWindowControlRadius);
}

bool showsFocus(const QStyleOption *option)
{
    return option->state.testFlags(QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange);
}

// 滚动条上从 start 到 end 的一段。
QRect scrollSpan(const QStyleOptionSlider *bar, int start, int end)
{
    const QRect &area = bar->rect;
    return bar->orientation == Qt::Vertical ? QRect(area.x(), area.y() + start, area.width(), end - start)
                                            : QRect(area.x() + start, area.y(), end - start, area.height());
}

// 滚动条只有可以拖的一段和它前后的空处，没有箭头按钮。
QRect scrollPart(const QStyleOptionSlider *bar, QStyle::SubControl part)
{
    const int length = std::max(bar->rect.width(), bar->rect.height());
    const int range = bar->maximum - bar->minimum;
    const int handle = std::max(int(qint64(length) * bar->pageStep / (range + bar->pageStep)), kMinScrollHandle);
    const int start = QStyle::sliderPositionFromValue(bar->minimum, bar->maximum, bar->sliderPosition, length - handle);
    switch (part) {
    case QStyle::SC_ScrollBarSlider:
        return scrollSpan(bar, start, start + handle);
    case QStyle::SC_ScrollBarGroove:
        return bar->rect;
    case QStyle::SC_ScrollBarSubPage:
        return scrollSpan(bar, 0, start);
    case QStyle::SC_ScrollBarAddPage:
        return scrollSpan(bar, start + handle, length);
    default:
        return {};
    }
}

class Style : public QProxyStyle {
public:
    using QProxyStyle::polish;

    void polish(QPalette &palette) override
    {
        QProxyStyle::polish(palette);
        const bool dark = isDark();
        const QColor text = dark ? kDarkWindowText : kLightWindowText;
        palette.setColor(QPalette::Window, dark ? kDarkWindowBackground : kLightBackground);
        palette.setColor(QPalette::AlternateBase, dark ? QColor(38, 38, 41) : QColor(236, 236, 239));
        palette.setColor(QPalette::Base, dark ? kDarkWindowField : kLightField);
        for (const QPalette::ColorRole role : {QPalette::Accent, QPalette::Highlight})
            palette.setColor(role, dark ? kAccent : kLightAccent);
        palette.setColor(QPalette::Light, dark ? QColor(108, 108, 114) : QColor(255, 255, 255));
        for (const auto &[role, color] : {
                 std::pair(QPalette::WindowText, text),
                 std::pair(QPalette::Text, text),
                 std::pair(QPalette::ButtonText, text),
                 std::pair(QPalette::PlaceholderText, dark ? QColor(160, 160, 167) : QColor(116, 116, 123)),
                 std::pair(QPalette::HighlightedText, QColor(Qt::white)),
             }) {
            palette.setColor(role, color);
            palette.setColor(QPalette::Disabled, role, withOpacity(color, kWindowDisabledOpacity));
        }
    }

    void polish(QWidget *widget) override
    {
        QProxyStyle::polish(widget);
        const bool hovers = qobject_cast<QPushButton *>(widget) || qobject_cast<QComboBox *>(widget);
        const bool isNumber = qobject_cast<QSpinBox *>(widget);
        // 面板里的输入框和滚动条由面板的样式表画。
        const bool isOwn = widget->style() == this;
        auto *field = qobject_cast<QLineEdit *>(widget);
        const bool isField = field && isOwn;
        // 数量的底色画在外面，里面的输入框不用再画。
        if (field && qobject_cast<QSpinBox *>(field->parentWidget()))
            field->setFrame(false);
        if (qobject_cast<QScrollBar *>(widget) && isOwn) {
            widget->setAttribute(Qt::WA_Hover);
            // 没有底色，露出后面的窗口。
            widget->setAttribute(Qt::WA_OpaquePaintEvent, false);
        }
        if (hovers || isNumber || isField) {
            widget->setAttribute(Qt::WA_Hover);
            // 焦点的框自己画，macOS 不用再画一圈。
            widget->setAttribute(Qt::WA_MacShowFocusRect, false);
        }
        // 换样式表时会再来一次。
        if (hovers && !widget->findChild<QObject *>(kHoverName, Qt::FindDirectChildrenOnly))
            new Hover(widget);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        switch (element) {
        case CE_PushButton:
            drawButton(static_cast<const QStyleOptionButton *>(option), painter, widget);
            break;
        case CE_ComboBoxLabel: {
            const auto *combo = static_cast<const QStyleOptionComboBox *>(option);
            painter->setPen(combo->palette.color(QPalette::ButtonText));
            painter->drawText(combo->rect.adjusted(kComboPadding, 0, -kComboArrowWidth, 0), Qt::AlignVCenter,
                              combo->currentText);
            break;
        }
        case CE_ProgressBar:
            drawProgress(static_cast<const QStyleOptionProgressBar *>(option), painter);
            break;
        default:
            painter->restore();
            QProxyStyle::drawControl(element, option, painter, widget);
            return;
        }
        painter->restore();
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        switch (element) {
        case PE_IndicatorCheckBox:
            drawCheck(option, painter);
            break;
        case PE_FrameFocusRect:
            if (showsFocus(option))
                drawFocus(painter, option->rect, kCheckRadius, option->palette);
            break;
        case PE_PanelLineEdit:
            if (static_cast<const QStyleOptionFrame *>(option)->lineWidth > 0) {
                painter->setPen(Qt::NoPen);
                painter->setBrush(controlColor(option->palette));
                painter->drawRoundedRect(option->rect, kWindowControlRadius, kWindowControlRadius);
                if (option->state.testFlag(State_HasFocus))
                    drawFocus(painter, option->rect, kWindowControlRadius, option->palette);
            }
            break;
        default:
            painter->restore();
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }
        painter->restore();
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter,
                            const QWidget *widget) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        switch (control) {
        case CC_SpinBox:
            drawNumber(static_cast<const QStyleOptionSpinBox *>(option), painter);
            break;
        case CC_ComboBox:
            drawCombo(option, painter, widget);
            break;
        case CC_ScrollBar:
            drawScrollBar(static_cast<const QStyleOptionSlider *>(option), painter);
            break;
        default:
            painter->restore();
            QProxyStyle::drawComplexControl(control, option, painter, widget);
            return;
        }
        painter->restore();
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
    {
        switch (metric) {
        case PM_IndicatorWidth:
        case PM_IndicatorHeight:
            return kCheckSize;
        case PM_CheckBoxLabelSpacing:
            return kCheckSpacing;
        case PM_ScrollBarExtent:
            return kScrollBarWidth;
        default:
            return QProxyStyle::pixelMetric(metric, option, widget);
        }
    }

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *result) const override
    {
        // macOS 的滚动条不用时自动消失，那种由系统画。
        if (hint == SH_ScrollBar_Transient)
            return false;
        return QProxyStyle::styleHint(hint, option, widget, result);
    }

    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const override
    {
        switch (element) {
        // macOS 的控件四周有空白，那里的样式让布局不把空白算在内。这里的控件画满整个范围。
        case SE_CheckBoxLayoutItem:
        case SE_ComboBoxLayoutItem:
        case SE_ProgressBarLayoutItem:
        case SE_PushButtonLayoutItem:
        case SE_SpinBoxLayoutItem:
        // 按钮能点到的范围。
        case SE_PushButtonBevel:
            return option->rect;
        // 勾选框紧靠左边，和上下的文字对齐。
        case SE_CheckBoxIndicator:
        case SE_CheckBoxContents:
        case SE_CheckBoxFocusRect:
        case SE_CheckBoxClickRect:
            return QCommonStyle::subElementRect(element, option, widget);
        case SE_LineEditContents:
            if (static_cast<const QStyleOptionFrame *>(option)->lineWidth > 0)
                return option->rect.adjusted(kFieldPadding, 0, -kFieldPadding, 0);
            return option->rect;
        default:
            return QProxyStyle::subElementRect(element, option, widget);
        }
    }

    QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl part,
                         const QWidget *widget) const override
    {
        const QRect area = option->rect;
        if (control == CC_ScrollBar)
            return scrollPart(static_cast<const QStyleOptionSlider *>(option), part);
        if (control != CC_SpinBox)
            return QProxyStyle::subControlRect(control, option, part, widget);
        switch (part) {
        case SC_SpinBoxDown:
            return {area.x(), area.y(), kStepWidth, area.height()};
        case SC_SpinBoxUp:
            return {area.right() + 1 - kStepWidth, area.y(), kStepWidth, area.height()};
        default:
            return area.adjusted(kStepWidth, 0, -kStepWidth, 0);
        }
    }

    SubControl hitTestComplexControl(ComplexControl control, const QStyleOptionComplex *option, const QPoint &pos,
                                     const QWidget *widget) const override
    {
        // 按 subControlRect() 判断，不用系统的样式自己的算法。
        if (control == CC_SpinBox || control == CC_ScrollBar)
            return QCommonStyle::hitTestComplexControl(control, option, pos, widget);
        return QProxyStyle::hitTestComplexControl(control, option, pos, widget);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contents,
                           const QWidget *widget) const override
    {
        switch (type) {
        case CT_PushButton:
            return {contents.width() + 2 * kButtonPadding, kControlHeight};
        case CT_CheckBox:
            return QCommonStyle::sizeFromContents(type, option, contents, widget);
        case CT_ComboBox:
            return {contents.width() + kComboPadding + kComboArrowWidth, kControlHeight};
        case CT_SpinBox:
            return {contents.width() + 2 * kStepWidth, kControlHeight};
        case CT_LineEdit:
            return {contents.width() + 2 * kFieldPadding, kControlHeight};
        case CT_ProgressBar:
            return {contents.width(), kProgressHeight};
        default:
            return QProxyStyle::sizeFromContents(type, option, contents, widget);
        }
    }

private:
    static void drawButton(const QStyleOptionButton *button, QPainter *painter, const QWidget *widget)
    {
        const QPalette &palette = button->palette;
        const bool isMain = button->state.testFlag(State_Enabled)
            && (button->state.testFlag(State_On) || button->features.testFlag(QStyleOptionButton::DefaultButton));
        if (isMain)
            drawControlShape(painter, button, palette.color(QPalette::Accent), Qt::black, widget);
        else
            drawControlShape(painter, button, controlColor(palette), palette.color(QPalette::WindowText), widget);
        QFont font = painter->font();
        font.setWeight(QFont::Medium);
        painter->setFont(font);
        painter->setPen(isMain ? Qt::white : palette.color(QPalette::ButtonText));
        painter->drawText(button->rect, Qt::AlignCenter, button->text);
        if (showsFocus(button))
            drawFocus(painter, button->rect, kWindowControlRadius, palette);
    }

    static void drawCombo(const QStyleOption *option, QPainter *painter, const QWidget *widget)
    {
        const QPalette &palette = option->palette;
        drawControlShape(painter, option, controlColor(palette), palette.color(QPalette::WindowText), widget);
        // 上下两个小箭头。
        const QPointF center(option->rect.right() + 1 - kComboArrowWidth / 2.0, option->rect.height() / 2.0);
        painter->setPen(roundPen(palette.color(QPalette::PlaceholderText), 1.5));
        for (const int side : {-1, 1})
            painter->drawPolyline(QPolygonF{center + QPointF(-3, side * 2.5), center + QPointF(0, side * 5.5),
                                            center + QPointF(3, side * 2.5)});
        if (showsFocus(option))
            drawFocus(painter, option->rect, kWindowControlRadius, palette);
    }

    void drawNumber(const QStyleOptionSpinBox *number, QPainter *painter) const
    {
        const QPalette &palette = number->palette;
        painter->setPen(Qt::NoPen);
        painter->setBrush(controlColor(palette));
        painter->drawRoundedRect(number->rect, kWindowControlRadius, kWindowControlRadius);
        for (const auto &[part, step] : {std::pair(SC_SpinBoxDown, QAbstractSpinBox::StepDownEnabled),
                                         std::pair(SC_SpinBoxUp, QAbstractSpinBox::StepUpEnabled)}) {
            const QRectF area = subControlRect(CC_SpinBox, number, part, nullptr);
            const bool canStep = number->stepEnabled.testFlag(step);
            if (canStep && number->activeSubControls == part) {
                const bool isPressed = number->state.testFlag(State_Sunken);
                painter->setPen(Qt::NoPen);
                painter->setBrush(withOpacity(palette.color(QPalette::WindowText),
                                              isPressed ? kWindowPressedOpacity : kWindowHoverOpacity));
                painter->drawRoundedRect(area.adjusted(2, 2, -2, -2), kWindowControlRadius - 2,
                                         kWindowControlRadius - 2);
            }
            const QColor color = palette.color(QPalette::PlaceholderText);
            painter->setPen(roundPen(canStep ? color : withOpacity(color, kWindowDisabledOpacity), 1.5));
            const QPointF center = area.center();
            painter->drawLine(center - QPointF(kStepSize / 2, 0), center + QPointF(kStepSize / 2, 0));
            if (part == SC_SpinBoxUp)
                painter->drawLine(center - QPointF(0, kStepSize / 2), center + QPointF(0, kStepSize / 2));
        }
        if (number->state.testFlag(State_HasFocus))
            drawFocus(painter, number->rect, kWindowControlRadius, palette);
    }

    static void drawScrollBar(const QStyleOptionSlider *bar, QPainter *painter)
    {
        // 设置窗口的页面一直留着滚动条的位置，不用滚动时什么也不画。
        if (bar->maximum == bar->minimum)
            return;
        constexpr qreal inset = (kScrollBarWidth - kScrollHandleWidth) / 2;
        const bool isUsed = bar->state.testAnyFlags(State_MouseOver | State_Sunken);
        painter->setPen(Qt::NoPen);
        painter->setBrush(
            withOpacity(bar->palette.color(QPalette::WindowText), isUsed ? 0.4 : kWindowScrollBarOpacity));
        painter->drawRoundedRect(QRectF(scrollPart(bar, SC_ScrollBarSlider)).adjusted(inset, inset, -inset, -inset),
                                 kScrollHandleWidth / 2, kScrollHandleWidth / 2);
    }

    static void drawCheck(const QStyleOption *option, QPainter *painter)
    {
        const QPalette &palette = option->palette;
        const QRectF box = option->rect;
        if (!option->state.testFlag(State_On)) {
            painter->setPen(QPen(withOpacity(palette.color(QPalette::WindowText), 0.25), 1));
            painter->setBrush(controlColor(palette));
            painter->drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), kCheckRadius, kCheckRadius);
            return;
        }
        painter->setPen(Qt::NoPen);
        painter->setBrush(palette.color(QPalette::Accent));
        painter->drawRoundedRect(box, kCheckRadius, kCheckRadius);
        painter->setPen(roundPen(Qt::white, 1.8));
        painter->setBrush(Qt::NoBrush);
        painter->drawPolyline(QPolygonF{box.topLeft() + QPointF(4.2, 8.3), box.topLeft() + QPointF(6.9, 11),
                                        box.topLeft() + QPointF(11.8, 5.2)});
    }

    static void drawProgress(const QStyleOptionProgressBar *bar, QPainter *painter)
    {
        const QPalette &palette = bar->palette;
        const QRectF area = bar->rect;
        qreal length = area.width();
        if (bar->textVisible) {
            painter->setPen(palette.color(QPalette::PlaceholderText));
            painter->drawText(area, Qt::AlignRight | Qt::AlignVCenter, bar->text);
            // 按最宽的数字留位置，数字变化时长条的长度不变。
            length -= kProgressSpacing + bar->fontMetrics.horizontalAdvance("100%");
        }
        QPainterPath groove;
        groove.addRoundedRect(QRectF(area.x(), area.center().y() - kGrooveHeight / 2, length, kGrooveHeight),
                              kGrooveHeight / 2, kGrooveHeight / 2);
        painter->fillPath(groove, withOpacity(palette.color(QPalette::WindowText), kWindowGrooveOpacity));
        // 和底槽一样长的长条从左边移进来，露在底槽里的就是已完成的部分，进度很小时也不会超出底槽的圆角。
        const qreal done = length * bar->progress / bar->maximum;
        painter->fillPath(groove.intersected(groove.translated(done - length, 0)), palette.color(QPalette::Accent));
    }
};

} // namespace

void installStyle()
{
    QApplication::setStyle(new Style);
}

QColor controlColor(const QPalette &palette)
{
    return withOpacity(palette.color(QPalette::Active, QPalette::WindowText), 0.065);
}

QColor lineColor(const QPalette &palette)
{
    return withOpacity(palette.color(QPalette::Active, QPalette::WindowText), kWindowLineOpacity);
}

void drawCard(QPainter *painter, const QRectF &area, const QPalette &palette)
{
    painter->setPen(QPen(lineColor(palette), 1));
    painter->setBrush(palette.color(QPalette::Base));
    painter->drawRoundedRect(area.adjusted(0.5, 0.5, -0.5, -0.5), kCardRadius, kCardRadius);
}

void drawShadow(QPainter *painter, const QRectF &area, qreal radius)
{
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 12));
    for (const qreal spread : {1.5, 1.0, 0.5})
        painter->drawRoundedRect(area.adjusted(-spread, 1 - spread, spread, 1 + spread), radius + spread,
                                 radius + spread);
}

void drawFocus(QPainter *painter, const QRectF &area, qreal radius, const QPalette &palette)
{
    constexpr qreal inset = kFocusWidth / 2;
    painter->setPen(QPen(palette.color(QPalette::Accent), kFocusWidth));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(area.adjusted(inset, inset, -inset, -inset), radius - inset, radius - inset);
}

} // namespace stasis::ui
