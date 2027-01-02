#pragma once

#include <QList>
#include <QWidget>

class QStackedWidget;
class QTabBar;
class QVBoxLayout;

namespace stasis {
class GlobalShortcuts;
struct Command;
} // namespace stasis

namespace stasis::settings {

class ShortcutRow;

// 设置里的“快捷键”：上面的标签切换截图和标注，下面列出它们的快捷键。
class ShortcutsPage : public QWidget {
    Q_OBJECT

public:
    explicit ShortcutsPage(GlobalShortcuts *globalShortcuts);

    // 重新注册全部全局快捷键。注册不了的在那一行说明原因，返回有没有这样的。
    bool registerAll();

private:
    // 在 layout 里加一块底板，列出 commands 的快捷键。
    void addShortcuts(QVBoxLayout *layout, const QList<Command> &commands);
    // 用户给 row 按下了新的快捷键。不能用时说明原因，等用户换一个。
    void change(ShortcutRow *row, const QKeySequence &shortcut);
    // shortcut 不能用在 command 上的原因，可以用时为空。
    QString problemWith(const Command &command, const QKeySequence &shortcut) const;
    // row 在现在的标签页里。
    void showProblem(ShortcutRow *row, const QString &problem);
    void restoreDefaults();

    GlobalShortcuts *m_globalShortcuts = nullptr;
    QTabBar *m_tabs = nullptr;
    // 每个标签页的内容，都是 ScrollingContent。
    QStackedWidget *m_stack = nullptr;
    QList<ShortcutRow *> m_rows;
};

} // namespace stasis::settings
