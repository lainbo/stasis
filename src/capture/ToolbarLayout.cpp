#include "capture/ToolbarLayout.h"

#include "capture/Shortcuts.h"
#include "platform/Translation.h"

#include <QAction>
#include <QSettings>

#include <algorithm>

namespace stasis {

namespace {

constexpr auto kButtonsKey = "toolbar/buttons";

using platform::tr;

ToolbarButton buttonFor(const Command &command)
{
    return {.id = command.settingsKey, .name = command.name, .icon = command.icon};
}

ToolbarButton buttonFor(const QList<Tool> &group)
{
    ToolbarButton button = buttonFor(toolCommand(toolSpec(group.first())));
    for (const Tool tool : group.sliced(1))
        button.name += tr("list.separator") + toolSpec(tool).name();
    button.hasMenu = group.size() > 1;
    return button;
}

} // namespace

ToolbarButton undoButton()
{
    return {
        .id = QStringLiteral("undo"),
        .name = tr("command.undo"),
        .icon = QStringLiteral(":/icons/undo.svg"),
    };
}

ToolbarButton redoButton()
{
    return {
        .id = QStringLiteral("redo"),
        .name = tr("command.redo"),
        .icon = QStringLiteral(":/icons/redo.svg"),
    };
}

ToolbarButton leaveButton()
{
    return {
        .id = QStringLiteral("leave"),
        .name = tr("command.leave"),
        .icon = QStringLiteral(":/icons/close.svg"),
        .isRequired = true,
    };
}

QList<ToolbarButton> toolbarButtons()
{
    QList<ToolbarButton> buttons;
    for (const QList<Tool> &group : toolGroups())
        buttons.append(buttonFor(group));
    buttons << undoButton() << redoButton();
    for (const Command &command : {longCaptureCommand(), recordCommand(), delayedCaptureCommand()})
        buttons.append(buttonFor(command));
    buttons.append(leaveButton());
    for (const Command &command : {pinCommand(), extractTextCommand(), saveCommand(), copyCommand()})
        buttons.append(buttonFor(command));
    buttons.last().isRequired = true;
    return buttons;
}

const QList<QList<Tool>> &toolGroups()
{
    static const QList<QList<Tool>> groups{
        {Tool::Arrow, Tool::Line},
        {Tool::Rectangle, Tool::Ellipse, Tool::Spotlight},
        {Tool::Text},
        {Tool::Number},
        {Tool::Pen},
        {Tool::Highlighter},
        {Tool::Mosaic},
    };
    return groups;
}

QStringList defaultToolbar()
{
    QStringList items;
    for (const QList<Tool> &group : toolGroups())
        items.append(buttonFor(group).id);
    return items << kToolbarSeparator << undoButton().id << redoButton().id << kToolbarSeparator
                 << longCaptureCommand().settingsKey << recordCommand().settingsKey << kToolbarSeparator
                 << leaveButton().id << pinCommand().settingsKey << extractTextCommand().settingsKey
                 << saveCommand().settingsKey << copyCommand().settingsKey;
}

QStringList savedToolbar()
{
    const QList<ToolbarButton> buttons = toolbarButtons();
    QStringList items = QSettings().value(kButtonsKey).toStringList();
    // 换回旧版本时，可能有这个版本还没有的按钮。
    items.removeIf([&buttons](const QString &item) {
        return item != kToolbarSeparator && std::ranges::find(buttons, item, &ToolbarButton::id) == buttons.end();
    });
    return items.isEmpty() ? defaultToolbar() : items;
}

void saveToolbar(const QStringList &items)
{
    // 和默认的相同时不保存，以后改了默认值，没有改过的用户跟着变。
    if (items == defaultToolbar())
        QSettings().remove(kButtonsKey);
    else
        QSettings().setValue(kButtonsKey, items);
}

QList<QList<QAction *>> arrangeToolbar(const QList<QList<QAction *>> &buttons)
{
    QList<QList<QAction *>> arranged;
    for (const QString &item : savedToolbar()) {
        const auto button = std::ranges::find(
            buttons, item, [](const QList<QAction *> &actions) { return actions.first()->objectName(); });
        if (item == kToolbarSeparator)
            arranged.append(QList<QAction *>{});
        else if (button != buttons.end())
            arranged.append(*button);
    }
    return arranged;
}

} // namespace stasis
