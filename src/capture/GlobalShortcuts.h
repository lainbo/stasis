#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <map>

namespace stasis {

struct Command;

namespace platform {
class GlobalHotkey;
}

// 在任何程序里都能用的快捷键，按用户的设置注册到系统。
class GlobalShortcuts : public QObject {
    Q_OBJECT

public:
    explicit GlobalShortcuts(QObject *parent = nullptr);

    // command 是 globalCommands() 里的一个。按下快捷键时它发出 activated()。
    platform::GlobalHotkey *hotkey(const Command &command) const;

    // 注册用户设置的全部快捷键，返回注册不了的功能。
    QList<Command> registerAll();
    // 全部停用，直到下次 registerAll()。
    void unregisterAll();

private:
    // 键是 Command::settingsKey。
    std::map<QString, platform::GlobalHotkey *> m_hotkeys;
};

} // namespace stasis
