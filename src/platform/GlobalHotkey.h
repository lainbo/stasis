#pragma once

#include <QKeySequence>
#include <QObject>

#include <memory>

namespace stasis::platform {

// 全局快捷键：本程序不在前台时也能触发。
class GlobalHotkey : public QObject {
    Q_OBJECT

public:
    explicit GlobalHotkey(QObject *parent = nullptr);
    ~GlobalHotkey() override;

    // 注册快捷键，替换之前注册的那个。只使用 shortcut 的第一个组合键。
    // 按键不受支持或已被其他程序占用时返回 false。
    bool setShortcut(const QKeySequence &shortcut);
    QKeySequence shortcut() const;

signals:
    void activated();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace stasis::platform
