#pragma once

#include "capture/Shortcuts.h"

#include <QWidget>

class QLabel;
class QPushButton;

namespace stasis::ui {
class ShortcutField;
}

namespace stasis::settings {

// 设置里的一行：左边是功能的图标和名称，右边是它的快捷键，点一下就能换。
class ShortcutRow : public QWidget {
    Q_OBJECT

public:
    ShortcutRow(Command command, QWidget *parent);

    const Command &command() const { return m_command; }
    // 换成了新的快捷键，不再等用户按键。
    void accept(const QKeySequence &shortcut);
    // 在下面说明按下的快捷键为什么不能用，用户重新开始换的时候收起。
    void showProblem(const QString &problem);

signals:
    // 开始或不再等用户按键。
    void recordingChanged(bool recording);
    // 用户按下了新的快捷键 shortcut，点“清除”时为空。
    void entered(const QKeySequence &shortcut);

private:
    Command m_command;
    ui::ShortcutField *m_field = nullptr;
    QPushButton *m_clearButton = nullptr;
    QLabel *m_problem = nullptr;
};

} // namespace stasis::settings
