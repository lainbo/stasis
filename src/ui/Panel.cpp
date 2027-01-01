#include "ui/Panel.h"

#include "ui/Appearance.h"
#include "ui/Colors.h"
#include "ui/Style.h"

#include "ui/Icon.h"

#include <QAbstractScrollArea>
#include <QAction>
#include <QEvent>
#include <QPainter>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <utility>

namespace stasis::ui {

namespace {

// $ 开头的由 applyPanelControlStyle() 换成现在的外观用的数值，$text 写成“0, 0, 0”这样。
// 替换时不看后面还有没有字母，一个名字不能是另一个的开头。
// 面板的底色和边框由 PanelBackground 画，带滚动条的列表除外。shortcut 和 detail 是提示里的快捷键和说明。
constexpr auto kStyleSheet = R"(
QAbstractScrollArea[stasisPanel="true"] {
    background: $background;
    border: 1px solid rgba($text, $border);
    border-radius: $panelRadius;
}
QLabel, QLineEdit, QListView, QTextEdit {
    color: rgb($text);
}
QLabel:disabled, QToolButton:disabled, QListView::item:disabled {
    color: rgba($text, $disabled);
}
QLabel#shortcut {
    background: rgba($text, $hover);
    border-radius: $shortcutRadius;
    color: rgba($text, 0.7);
    padding: 1px 5px;
}
QLabel#detail {
    color: rgba($text, 0.6);
}
QToolButton {
    color: $normal;
    border: none;
    border-radius: $buttonRadius;
    padding: $buttonPadding;
}
QToolButton:hover {
    background: rgba($text, $hover);
}
QToolButton:pressed {
    background: rgba($text, $pressed);
}
QToolButton:checked {
    background: $chosen;
    color: $onChosen;
}
*[stasisOptions="true"] QToolButton:checked {
    background: $optionChosen;
    color: $onOptionChosen;
}
QToolButton[stasisPrimary="true"] {
    background: rgba($primary, $tint);
    margin-left: $gapBefore;
    font-size: 13px;
    font-weight: 600;
}
QToolButton[stasisPrimary="true"]:hover {
    background: rgba($primary, $pointedTint);
}
QToolButton[popupMode="1"] {
    padding-right: $menuSpace;
}
QToolButton::menu-button {
    border: none;
    background: transparent;
    width: $menuSpace;
}
QToolButton::menu-arrow {
    width: 10px;
    height: 10px;
    subcontrol-position: left center;
}
QToolButton[popupMode="2"] {
    background: $field;
    border: 1px solid rgba($text, $border);
    border-radius: $inputRadius;
    padding: 3px 5px;
}
QToolButton::menu-indicator {
    image: none;
}
QLineEdit {
    background: $field;
    border: 1px solid rgba($text, $border);
    border-radius: $inputRadius;
    padding: 3px 6px;
}
QLineEdit[invalid="true"] {
    border-color: $invalid;
}
QListView {
    padding: $listPadding;
}
QListView::item {
    border-radius: $itemRadius;
    padding: 4px 2px;
}
QListView::item:hover:enabled {
    background: rgba($text, $hover);
}
QListView::item:selected {
    background: rgba($text, $pressed);
    color: rgb($text);
}
/* 滑杆的高度和滑块一样，而且是偶数，滑块才不会被切掉一行，也不会落在半个像素上。 */
QSlider:horizontal {
    height: 20px;
}
QSlider::groove:horizontal {
    height: 4px;
    border-radius: 2px;
    background: rgba($text, $groove);
}
QSlider::sub-page:horizontal {
    border-radius: 2px;
    background: palette(accent);
}
QSlider::sub-page:horizontal:disabled {
    background: rgba($text, $pressed);
}
/* 滑块是直径 16 的白色圆片，四周有一圈 2 宽、向外变淡的阴影，在白色的面板上也看得出来。
   样式表画的圆形边框在接缝处有深色的点，所以圆片和阴影都用渐变画。 */
QSlider::handle:horizontal {
    width: 20px;
    margin: -8px -2px;
    background: qradialgradient(cx: 0.5, cy: 0.5, radius: 0.5, fx: 0.5, fy: 0.5, stop: 0 white, stop: 0.78 white,
                                stop: 0.82 rgba(0, 0, 0, 0.28), stop: 1 rgba(0, 0, 0, 0));
}
QScrollBar:vertical {
    background: transparent;
    width: 8px;
}
QScrollBar::handle:vertical {
    background: rgba($text, $scrollBar);
    border-radius: 3px;
    margin-left: 2px;
    min-height: 24px;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
*[stasisSeparator="true"] {
    border-left: 1px solid rgba($text, $line);
    margin: 0 4px;
}
*[stasisField="true"] {
    background: $field;
    border-radius: $buttonRadius;
}
)";

// 经典样式里，带菜单的按钮右边留给箭头的宽度。
constexpr int kClassicMenuSpace = 18;
// 浮岛样式里，带菜单的按钮比普通按钮宽多少，和上面那个折角的大小、不透明度。折角只占图标中间的一小块。
constexpr int kMenuSpace = 10;
constexpr int kMenuArrowSize = 10;
constexpr qreal kMenuArrowOpacity = 0.65;

// 主要按钮有底色，左边和前一个按钮多隔开这么远。
constexpr int kPrimaryMargin = 2;
// 主要按钮从左到右：空白、图标、空白、文字、空白。图标自己四周还有一圈空白，所以左边的比右边少。
constexpr int kPrimaryLeft = 7;
constexpr int kPrimaryIconSize = 18;
constexpr int kPrimaryGap = 5;
constexpr int kPrimaryRight = 10;

// 浮岛样式里淡淡的强调色：主要按钮和选中的选项用它做底色，上面的图标和文字用 tintedColor()。
constexpr QColor kLightTinted(0x0B, 0x5F, 0xC6);
constexpr QColor kDarkTinted(0x9C, 0xCB, 0xFF);
constexpr qreal kLightTint = 0.12;
constexpr qreal kDarkTint = 0.3;
// 鼠标停留在主要按钮上时，底色深一些。
constexpr qreal kLightPointedTint = 0.18;
constexpr qreal kDarkPointedTint = 0.4;

// 鼠标停留时底色的圆角最小是多少。
constexpr qreal kMinInnerRadius = 4;

struct Look {
    PanelColors colors;
    PanelShape shape;
};

Look look()
{
    const bool dark = isDark();
    if (panelTheme() == PanelTheme::Classic) {
        const PanelShape shape{8, 6, 4, 2, 0.08, 0.16, 0.12, 0.18, 0.1};
        if (dark)
            return {{QColor(40, 40, 42), QColor(26, 26, 28), Qt::white}, shape};
        return {{kLightBackground, kLightField, Qt::black}, shape};
    }
    // 按钮的圆角比面板的小 padding，两层圆角才同心。
    constexpr qreal kRadius = 13;
    constexpr int kPadding = 5;
    // 深色的面板和压暗的画面差不多亮，鼠标停留、按下和分隔线都要比浅色时明显，四周的边框把面板和画面分开。
    if (dark)
        return {{QColor(46, 46, 50), QColor(30, 30, 33), kDarkWindowText},
                {kRadius, kRadius - kPadding, kPadding, 1, 0.15, 0.24, 0.18, 0.13, 0.26}};
    return {{kLightField, QColor(243, 243, 245), kLightWindowText},
            {kRadius, kRadius - kPadding, kPadding, 1, 0.08, 0.16, 0.13, 0.16, 0.16}};
}

// 面板上的强调色。面板的调色板在换外观时更新得比样式表晚，所以不从调色板取。
QColor accentColor()
{
    return isDark() ? kAccent : kLightAccent;
}

// 淡淡的强调色的底上，图标和文字的颜色。
QColor tintedColor()
{
    return isDark() ? kDarkTinted : kLightTinted;
}

// 淡淡的强调色盖在面板上以后的颜色。
QColor tintColor()
{
    return mixed(look().colors.background, accentColor(), isDark() ? kDarkTint : kLightTint);
}

bool isPanel(const QWidget *widget)
{
    return widget->property("stasisPanel").toBool();
}

// 画面板的底色和边框。样式表画带边框的圆角时，底色比控件小半个像素，边缘发虚，也和里面按钮的圆角对不齐。
class PanelBackground : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::Paint)
            return false;
        auto *panel = static_cast<QWidget *>(watched);
        const auto [colors, shape] = look();
        const QRectF area(panel->rect());
        QPainter painter(panel);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(colors.background);
        painter.drawRoundedRect(area, shape.radius, shape.radius);
        painter.setPen(QPen(withOpacity(colors.text, shape.borderOpacity), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(area.adjusted(0.5, 0.5, -0.5, -0.5), shape.radius - 0.5, shape.radius - 0.5);
        return false;
    }
};

class PanelButton : public QToolButton {
public:
    using QToolButton::QToolButton;

    // Qt 算工具按钮的大小时会多加几个像素，带菜单的按钮多加多少还要看系统的样式。浮岛样式的大小在这里定：
    // 图标四周各留 padding，带菜单的再加上折角的位置，主要按钮按图标和文字排出来的宽度算。
    QSize sizeHint() const override
    {
        QSize size = QToolButton::sizeHint();
        if (panelTheme() != PanelTheme::Island)
            return size;
        const int padding = panelShape().padding;
        size.setHeight(kPanelIconSize.height() + padding * 2);
        if (isPrimary())
            size.setWidth(kPrimaryMargin + kPrimaryLeft + kPrimaryIconSize + kPrimaryGap
                          + fontMetrics().horizontalAdvance(text()) + kPrimaryRight);
        else if (toolButtonStyle() == Qt::ToolButtonIconOnly && !icon().isNull())
            size.setWidth(iconSize().width() + padding * 2 + (popupMode() == MenuButtonPopup ? kMenuSpace : 0));
        return size;
    }

protected:
    // 旁白切换按钮时，Qt 只让动作跟着改变勾选，不发出 triggered()，也不管同一组里必须选中一个。这里改成和点击一样。
    void checkStateSet() override
    {
        QAction *action = defaultAction();
        if (!action || action->isChecked() == isChecked())
            return;
        action->trigger();
        setChecked(action->isChecked());
    }

    // 浮岛样式里，选中的按钮和主要按钮上的图标跟着底色换颜色。
    void initStyleOption(QStyleOptionToolButton *option) const override
    {
        QToolButton::initStyleOption(option);
        if (panelTheme() != PanelTheme::Island)
            return;
        if (isPrimary() || (isChecked() && isOption()))
            option->icon = recolored(option->icon, tintedColor(), tintColor());
        else if (isChecked())
            option->icon = onAccent(option->icon);
    }

    void paintEvent(QPaintEvent *event) override
    {
        if (panelTheme() != PanelTheme::Island) {
            QToolButton::paintEvent(event);
            return;
        }
        QStyleOptionToolButton option;
        initStyleOption(&option);
        const QIcon icon = option.icon;
        // 系统的样式会在带菜单的按钮上画它自己的箭头，样式表管不住，所以当成没有菜单的按钮来画，折角在下面画。
        option.features &= ~(QStyleOptionToolButton::MenuButtonPopup | QStyleOptionToolButton::HasMenu);
        option.subControls &= ~QStyle::SC_ToolButtonMenu;
        // Qt 把图标和文字挨在一起画。主要按钮的自己画，中间才留得出空白。
        if (isPrimary()) {
            option.icon = {};
            option.text.clear();
        }
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ToolButton, option);
        if (popupMode() == MenuButtonPopup) {
            static const QIcon arrow = createIcon(QStringLiteral(":/icons/chevron-down.svg"));
            painter.setOpacity(kMenuArrowOpacity);
            (isChecked() ? onAccent(arrow) : arrow)
                .paint(&painter,
                       QRect(width() - panelShape().padding - kMenuArrowSize, (height() - kMenuArrowSize) / 2,
                             kMenuArrowSize, kMenuArrowSize));
        }
        if (isPrimary()) {
            const int left = kPrimaryMargin + kPrimaryLeft;
            icon.paint(&painter, QRect(left, (height() - kPrimaryIconSize) / 2, kPrimaryIconSize, kPrimaryIconSize));
            painter.setPen(tintedColor());
            painter.drawText(rect().adjusted(left + kPrimaryIconSize + kPrimaryGap, 0, 0, 0),
                             Qt::AlignLeft | Qt::AlignVCenter, text());
        }
    }

private:
    bool isPrimary() const { return property("stasisPrimary").toBool(); }
    // 是不是放选项的面板里的按钮。
    bool isOption() const { return enclosingPanel(this)->property("stasisOptions").toBool(); }
    // 强调色的底上，图标是白色的。
    static QIcon onAccent(const QIcon &icon) { return recolored(icon, Qt::white, accentColor()); }
};

} // namespace

PanelColors panelColors()
{
    return look().colors;
}

QColor panelIconColor()
{
    return panelTheme() == PanelTheme::Classic ? QColor(0xde, 0xde, 0xe0) : QColor(0xe9, 0xe9, 0xeb);
}

PanelShape panelShape()
{
    return look().shape;
}

void applyPanelStyle(QWidget *panel)
{
    panel->setProperty("stasisPanel", true);
    if (qobject_cast<QAbstractScrollArea *>(panel))
        panel->setAttribute(Qt::WA_StyledBackground);
    else
        panel->installEventFilter(new PanelBackground(panel));
    applyPanelControlStyle(panel);
}

void applyPanelControlStyle(QWidget *widget)
{
    const auto update = [widget] {
        const auto [colors, shape] = look();
        const auto rgb = [](const QColor &color) {
            return QStringLiteral("%1, %2, %3").arg(color.red()).arg(color.green()).arg(color.blue());
        };
        const auto pixels = [](qreal length) { return QStringLiteral("%1px").arg(length); };
        const bool island = panelTheme() == PanelTheme::Island;
        const bool dark = isDark();
        const QString text = rgb(colors.text);
        const QString normal = QStringLiteral("rgba(%1, 0.85)").arg(text);
        const QString pressed = QStringLiteral("rgba(%1, %2)").arg(text).arg(shape.pressedOpacity);
        QString style = QString::fromUtf8(kStyleSheet);
        for (const auto &[name, value] : {
                 std::pair("$invalid", kPrimaryColor.name()),
                 std::pair("$background", colors.background.name()),
                 std::pair("$field", colors.field.name()),
                 // 选中的按钮：经典样式和按下时一样。浮岛样式里，工具栏上的是强调色的底加白色的内容，
                 // 选项是淡淡的强调色。
                 std::pair("$chosen", island ? accentColor().name() : pressed),
                 std::pair("$onChosen", island ? QStringLiteral("white") : normal),
                 std::pair("$optionChosen", island ? tintColor().name() : pressed),
                 std::pair("$onOptionChosen", island ? tintedColor().name() : normal),
                 std::pair("$primary", rgb(accentColor())),
                 std::pair("$tint", QString::number(dark ? kDarkTint : kLightTint)),
                 std::pair("$pointedTint", QString::number(dark ? kDarkPointedTint : kLightPointedTint)),
                 std::pair("$normal", normal),
                 std::pair("$text", text),
                 std::pair("$hover", QString::number(shape.hoverOpacity)),
                 std::pair("$pressed", QString::number(shape.pressedOpacity)),
                 std::pair("$disabled", QString::number(kPanelDisabledOpacity)),
                 std::pair("$line", QString::number(shape.lineOpacity)),
                 std::pair("$border", QString::number(shape.borderOpacity)),
                 std::pair("$groove", QString::number(shape.grooveOpacity)),
                 std::pair("$scrollBar", QString::number(kPanelScrollBarOpacity)),
                 std::pair("$menuSpace", pixels(island ? shape.padding + kMenuSpace : kClassicMenuSpace)),
                 std::pair("$buttonPadding", pixels(shape.padding)),
                 std::pair("$gapBefore", pixels(kPrimaryMargin)),
                 std::pair("$panelRadius", pixels(shape.radius)),
                 std::pair("$buttonRadius", pixels(shape.buttonRadius)),
                 // 浮岛样式里，这几样离面板的边多远，圆角就比面板的小多少：列表里的一项远 5（边框 1 加留白 4），
                 // 提示里的快捷键远 6。
                 std::pair("$listPadding", pixels(island ? 4 : 3)),
                 std::pair("$itemRadius", pixels(island ? shape.radius - 5 : 5)),
                 std::pair("$shortcutRadius", pixels(island ? shape.radius - 6 : 4)),
                 std::pair("$inputRadius", pixels(kPanelFieldRadius)),
             })
            style.replace(QLatin1StringView(name), value);
        widget->setStyleSheet(style);
    };
    update();
    onLookChanged(widget, update);
}

const QWidget *enclosingPanel(const QWidget *widget)
{
    for (const QWidget *panel = widget; panel; panel = panel->parentWidget()) {
        if (isPanel(panel))
            return panel;
    }
    return widget;
}

qreal panelInnerRadius(const QWidget *widget)
{
    const PanelShape shape = panelShape();
    if (panelTheme() != PanelTheme::Island)
        return shape.buttonRadius;
    const QWidget *panel = enclosingPanel(widget);
    const QRect place(widget->mapTo(panel, QPoint()), widget->size());
    const int distance =
        std::min({place.left(), place.top(), panel->width() - place.right() - 1, panel->height() - place.bottom() - 1});
    return std::clamp(shape.radius - distance, kMinInnerRadius, shape.buttonRadius);
}

bool coversPanel(const QRect &area, const QWidget *window)
{
    return std::ranges::any_of(window->findChildren<QWidget *>(), [&](const QWidget *widget) {
        return isPanel(widget) && widget->isVisible()
            && area.intersects(QRect(widget->mapToGlobal(QPoint()), widget->size()));
    });
}

QToolButton *createPanelButton(QWidget *parent)
{
    auto *button = new PanelButton(parent);
    button->setIconSize(kPanelIconSize);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

void markOptionsPanel(QWidget *panel)
{
    panel->setProperty("stasisOptions", true);
}

QWidget *createPanelSeparator(QWidget *parent)
{
    auto *separator = new QWidget(parent);
    separator->setProperty("stasisSeparator", true);
    separator->setAttribute(Qt::WA_StyledBackground);
    separator->setFixedSize(9, 18);
    return separator;
}

QWidget *createPanelField(QWidget *parent)
{
    auto *field = new QWidget(parent);
    field->setProperty("stasisField", true);
    field->setAttribute(Qt::WA_StyledBackground);
    return field;
}

} // namespace stasis::ui
