#include "capture/CaptureToolbar.h"

#include "platform/Windowing.h"
#include "ui/Panel.h"
#include "ui/ShortcutField.h"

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
        QObject::connect(menu->addAction(tool->icon(), tool->text()), &QAction::triggered, tool,
                         [tool] { tool->setChecked(true); });
        // 点选已有的标注也会换工具，按钮始终显示最近打开的那个。
        QObject::connect(tool, &QAction::toggled, button, [button, tool](bool checked) {
            if (checked)
                button->setDefaultAction(tool);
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
        // 文字按钮本身比图标按钮矮，撑到一样高，底色才能对齐。
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        button->setDefaultAction(item.first());
        if (item.first()->icon().isNull())
            button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        else if (item.first()->priority() == QAction::HighPriority)
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        if (item.size() > 1)
            addToolMenu(button, item);
        // 没有显示成按钮的工具，快捷键也能用。
        addActions(item);
        layout->addWidget(button);
    }
    adjustSize();
}

void showShortcutInToolTip(QAction *action, const QString &detail)
{
    QString toolTip = action->text();
    if (const QKeySequence shortcut = action->shortcut(); !shortcut.isEmpty())
        toolTip += u'\t' + ui::nativeShortcutText(shortcut);
    if (!detail.isEmpty())
        toolTip += u'\n' + detail;
    action->setToolTip(toolTip);
}

} // namespace stasis
