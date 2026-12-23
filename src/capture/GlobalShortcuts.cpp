#include "capture/GlobalShortcuts.h"

#include "capture/Shortcuts.h"
#include "platform/GlobalHotkey.h"

namespace stasis {

GlobalShortcuts::GlobalShortcuts(QObject *parent)
    : QObject(parent)
{
    for (const Command &command : globalCommands())
        m_hotkeys[command.settingsKey] = new platform::GlobalHotkey(this);
}

platform::GlobalHotkey *GlobalShortcuts::hotkey(const Command &command) const
{
    return m_hotkeys.at(command.settingsKey);
}

QList<Command> GlobalShortcuts::registerAll()
{
    // 同一个快捷键不能注册两次。两个功能交换了快捷键时，要先全部停用。
    unregisterAll();
    QList<Command> failed;
    for (const Command &command : globalCommands()) {
        // 用户清除了快捷键时不用注册。
        const QKeySequence shortcut = Shortcuts::shared()->shortcut(command);
        if (!shortcut.isEmpty() && !hotkey(command)->setShortcut(shortcut))
            failed.append(command);
    }
    return failed;
}

void GlobalShortcuts::unregisterAll()
{
    for (const auto &[key, hotkey] : m_hotkeys)
        hotkey->setShortcut({});
}

} // namespace stasis
