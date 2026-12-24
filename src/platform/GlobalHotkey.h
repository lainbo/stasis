#pragma once

#include <QKeySequence>
#include <QObject>

#include <memory>

class QKeyEvent;

namespace stasis::platform {

// 全局快捷键：本程序不在前台时也能触发。
class GlobalHotkey : public QObject {
    Q_OBJECT

public:
    explicit GlobalHotkey(QObject *parent = nullptr);
    ~GlobalHotkey() override;

    // 注册快捷键，替换之前注册的那个。只使用 shortcut 的第一个组合键。
    // 按键不受支持或已被其他程序占用时返回 false。macOS 通常不报告占用，其他程序或系统正在用的也返回 true。
    bool setShortcut(const QKeySequence &shortcut);
    QKeySequence shortcut() const;

    // 按键 event 对应的组合键。按住 Shift 时系统报告的是上面一排的符号，比如 ⇧1 是“!”，这里换回 1。
    static QKeySequence shortcutOf(const QKeyEvent *event);

signals:
    void activated();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace stasis::platform
