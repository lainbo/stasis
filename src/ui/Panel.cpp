#include "ui/Panel.h"

#include "ui/Appearance.h"
#include "ui/Colors.h"
#include "ui/Style.h"

#include <QAction>
#include <QGuiApplication>
#include <QStyleHints>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <utility>

namespace stasis::ui {

namespace {

// $ 开头的由 applyPanelControlStyle() 换成现在的外观用的数值，$text 写成“0, 0, 0”这样。
// 替换时不看后面还有没有字母，一个名字不能是另一个的开头。
// shortcut 和 detail 是提示里的快捷键和说明。
constexpr auto kStyleSheet = R"(
*[stasisPanel="true"] {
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
    border-radius: 4px;
    color: rgba($text, 0.7);
    padding: 1px 5px;
}
QLabel#detail {
    color: rgba($text, 0.6);
}
QToolButton {
    color: rgba($text, 0.85);
    border: none;
    border-radius: $buttonRadius;
    padding: 4px;
}
QToolButton:hover {
    background: rgba($text, $hover);
}
QToolButton:pressed, QToolButton:checked {
    background: rgba($text, $pressed);
}
QToolButton[popupMode="1"] {
    padding-right: 18px;
}
QToolButton::menu-button {
    border: none;
    background: transparent;
    width: 18px;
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
    padding: 3px;
}
QListView::item {
    border-radius: 5px;
    padding: 4px 2px;
}
QListView::item:hover:enabled {
    background: rgba($text, $hover);
}
QListView::item:selected {
    background: rgba($text, $pressed);
    color: rgb($text);
}
QSlider::groove:horizontal {
    height: 6px;
    border-radius: 3px;
    background: rgba($text, $groove);
}
QSlider::sub-page:horizontal {
    border-radius: 3px;
    background: palette(accent);
}
QSlider::sub-page:horizontal:disabled {
    background: rgba($text, $pressed);
}
QSlider::handle:horizontal {
    width: 18px;
    margin: -5px 0;
    border: 1px solid rgba($text, $line);
    border-radius: 8px;
    background: white;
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
    border-radius: 6px;
}
)";

bool isPanel(const QWidget *widget)
{
    return widget->property("stasisPanel").toBool();
}

class PanelButton : public QToolButton {
public:
    using QToolButton::QToolButton;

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
};

} // namespace

PanelColors panelColors()
{
    if (isDark())
        return {kDarkPanelBackground, kDarkPanelField, kDarkPanelText};
    return {kLightBackground, kLightField, kLightPanelText};
}

void applyPanelStyle(QWidget *panel)
{
    panel->setProperty("stasisPanel", true);
    panel->setAttribute(Qt::WA_StyledBackground);
    applyPanelControlStyle(panel);
}

void applyPanelControlStyle(QWidget *widget)
{
    const auto update = [widget] {
        const auto [background, field, text] = panelColors();
        const QString textRgb = QStringLiteral("%1, %2, %3").arg(text.red()).arg(text.green()).arg(text.blue());
        const auto pixels = [](qreal length) { return QStringLiteral("%1px").arg(length); };
        QString style = QString::fromUtf8(kStyleSheet);
        for (const auto &[name, value] : {
                 std::pair("$invalid", kPrimaryColor.name()),
                 std::pair("$background", background.name()),
                 std::pair("$field", field.name()),
                 std::pair("$text", textRgb),
                 std::pair("$hover", QString::number(kPanelHoverOpacity)),
                 std::pair("$pressed", QString::number(kPanelPressedOpacity)),
                 std::pair("$disabled", QString::number(kPanelDisabledOpacity)),
                 std::pair("$line", QString::number(kPanelLineOpacity)),
                 std::pair("$border", QString::number(kPanelBorderOpacity)),
                 std::pair("$groove", QString::number(kPanelGrooveOpacity)),
                 std::pair("$scrollBar", QString::number(kPanelScrollBarOpacity)),
                 std::pair("$panelRadius", pixels(kPanelRadius)),
                 std::pair("$buttonRadius", pixels(kPanelButtonRadius)),
                 std::pair("$inputRadius", pixels(kPanelFieldRadius)),
             })
            style.replace(QLatin1StringView(name), value);
        widget->setStyleSheet(style);
    };
    update();
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, widget, update);
}

const QWidget *enclosingPanel(const QWidget *widget)
{
    for (const QWidget *panel = widget; panel; panel = panel->parentWidget()) {
        if (isPanel(panel))
            return panel;
    }
    return widget;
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
