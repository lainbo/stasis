#include "ui/Panel.h"

#include "ui/Appearance.h"
#include "ui/Colors.h"

#include <QGuiApplication>
#include <QStyleHints>
#include <QToolButton>
#include <QWidget>

#include <algorithm>

namespace stasis::ui {

namespace {

// %1 是输入有误时边框的颜色，%2、%3 和 %4 依次是 PanelColors 里的三种颜色，%4 写成“0, 0, 0”这样。
// shortcut 和 detail 是提示里的快捷键和说明。
constexpr auto kStyleSheet = R"(
*[stasisPanel="true"] {
    background: %2;
    border: 1px solid rgba(%4, 0.18);
    border-radius: 8px;
}
QLabel, QLineEdit, QListView, QTextEdit {
    color: rgb(%4);
}
QLabel:disabled, QToolButton:disabled, QListView::item:disabled {
    color: rgba(%4, 0.25);
}
QLabel#shortcut {
    background: rgba(%4, 0.08);
    border-radius: 4px;
    color: rgba(%4, 0.7);
    padding: 1px 5px;
}
QLabel#detail {
    color: rgba(%4, 0.6);
}
QToolButton {
    color: rgba(%4, 0.85);
    border: none;
    border-radius: 6px;
    padding: 4px;
}
QToolButton:hover {
    background: rgba(%4, 0.08);
}
QToolButton:pressed, QToolButton:checked {
    background: rgba(%4, 0.16);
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
    background: %3;
    border: 1px solid rgba(%4, 0.18);
    border-radius: 5px;
    padding: 3px 5px;
}
QToolButton::menu-indicator {
    image: none;
}
QLineEdit {
    background: %3;
    border: 1px solid rgba(%4, 0.18);
    border-radius: 5px;
    padding: 3px 6px;
}
QLineEdit[invalid="true"] {
    border-color: %1;
}
QListView {
    padding: 3px;
}
QListView::item {
    border-radius: 5px;
    padding: 4px 2px;
}
QListView::item:hover:enabled {
    background: rgba(%4, 0.08);
}
QListView::item:selected {
    background: rgba(%4, 0.16);
    color: rgb(%4);
}
QSlider::groove:horizontal {
    height: 6px;
    border-radius: 3px;
    background: rgba(%4, 0.1);
}
QSlider::sub-page:horizontal {
    border-radius: 3px;
    background: palette(accent);
}
QSlider::sub-page:horizontal:disabled, QSlider::sub-page:horizontal:!active {
    background: rgba(%4, 0.16);
}
QSlider::handle:horizontal {
    width: 18px;
    margin: -5px 0;
    border: 1px solid rgba(%4, 0.12);
    border-radius: 8px;
    background: white;
}
QScrollBar:vertical {
    background: transparent;
    width: 8px;
}
QScrollBar::handle:vertical {
    background: rgba(%4, 0.25);
    border-radius: 3px;
    margin-left: 2px;
    min-height: 24px;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
*[stasisSeparator="true"] {
    border-left: 1px solid rgba(%4, 0.12);
    margin: 0 4px;
}
*[stasisField="true"] {
    background: %3;
    border-radius: 6px;
}
)";

bool isPanel(const QWidget *widget)
{
    return widget->property("stasisPanel").toBool();
}

} // namespace

PanelColors panelColors()
{
    if (isDark())
        return {QColor(40, 40, 42), QColor(26, 26, 28), Qt::white};
    return {QColor(245, 245, 247), Qt::white, Qt::black};
}

void applyPanelStyle(QWidget *panel)
{
    panel->setProperty("stasisPanel", true);
    panel->setAttribute(Qt::WA_StyledBackground);
    const auto update = [panel] {
        const auto [background, field, text] = panelColors();
        const QString textRgb = QStringLiteral("%1, %2, %3").arg(text.red()).arg(text.green()).arg(text.blue());
        panel->setStyleSheet(
            QString::fromUtf8(kStyleSheet).arg(kPrimaryColor.name(), background.name(), field.name(), textRgb));
    };
    update();
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, panel, update);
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
    auto *button = new QToolButton(parent);
    button->setIconSize(QSize(20, 20));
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
