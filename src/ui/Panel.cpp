#include "ui/Panel.h"

#include "ui/Colors.h"

#include <QToolButton>
#include <QWidget>

namespace stasis::ui {

namespace {

constexpr auto kStyleSheet = R"(
*[stasisPanel="true"] {
    background: #f5f5f7;
    border: 1px solid rgba(0, 0, 0, 0.18);
    border-radius: 8px;
}
QToolButton {
    border: none;
    border-radius: 6px;
    padding: 4px;
}
QToolButton:hover {
    background: rgba(0, 0, 0, 0.08);
}
QToolButton:pressed, QToolButton:checked {
    background: rgba(0, 0, 0, 0.16);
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
    background: white;
    border: 1px solid rgba(0, 0, 0, 0.18);
    border-radius: 5px;
    padding: 3px 5px;
}
QToolButton::menu-indicator {
    image: none;
}
QLineEdit {
    background: white;
    border: 1px solid rgba(0, 0, 0, 0.18);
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
    background: rgba(0, 0, 0, 0.08);
}
QListView::item:selected {
    background: rgba(0, 0, 0, 0.16);
    color: palette(text);
}
QScrollBar:vertical {
    background: transparent;
    width: 8px;
}
QScrollBar::handle:vertical {
    background: rgba(0, 0, 0, 0.25);
    border-radius: 3px;
    margin-left: 2px;
    min-height: 24px;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
*[stasisSeparator="true"] {
    border-left: 1px solid rgba(0, 0, 0, 0.12);
    margin: 0 4px;
}
)";

} // namespace

void applyPanelStyle(QWidget *panel)
{
    panel->setProperty("stasisPanel", true);
    panel->setAttribute(Qt::WA_StyledBackground);
    panel->setStyleSheet(QString::fromUtf8(kStyleSheet).arg(kPrimaryColor.name()));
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

} // namespace stasis::ui
