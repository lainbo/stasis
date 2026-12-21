#include "capture/CaptureToolbar.h"

#include "platform/Windowing.h"
#include "ui/Panel.h"

#include <QAction>
#include <QHBoxLayout>
#include <QMenu>
#include <QToolButton>

namespace stasis {

namespace {

void addToolMenu(QToolButton *button, const QList<QAction *> &tools)
{
    auto *menu = new QMenu(button);
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu] { platform::preparePopupWindow(menu); });
    for (QAction *tool : tools) {
        // 从菜单里选的工具总是打开，不像点按钮那样切换开关。
        QObject::connect(menu->addAction(tool->icon(), tool->text()), &QAction::triggered, button, [button, tool] {
            button->setDefaultAction(tool);
            tool->setChecked(true);
        });
    }
    button->setMenu(menu);
    button->setPopupMode(QToolButton::MenuButtonPopup);
}

} // namespace

CaptureToolbar::CaptureToolbar(const QList<QList<QAction *>> &items, QWidget *parent)
    : QWidget(parent)
{
    ui::applyPanelStyle(this);
    setCursor(Qt::ArrowCursor);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(2);
    for (const QList<QAction *> &item : items) {
        if (item.isEmpty()) {
            layout->addWidget(ui::createPanelSeparator(this));
            continue;
        }
        QToolButton *button = ui::createPanelButton(this);
        button->setDefaultAction(item.first());
        if (item.size() > 1)
            addToolMenu(button, item);
        layout->addWidget(button);
    }
    adjustSize();
}

} // namespace stasis
