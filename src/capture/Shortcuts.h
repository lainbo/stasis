#pragma once

#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QString>

class QAction;

namespace stasis {

struct ToolSpec;

// 可以在设置里改快捷键的功能。
struct Command {
    // 在 QSettings 里保存快捷键时用的名字，不随界面文字变化。
    QString settingsKey;
    QString name;
    QString icon;
    QKeySequence defaultShortcut;
    // 鼠标停在工具栏的按钮上时，名称下面的说明。
    QString detail;
    // 快捷键在任何程序里都有效，其余的只在截图界面里有效。
    bool isGlobal = false;
};

const Command &captureCommand();
const Command &pinCopiedCommand();
const Command &longCaptureCommand();
const Command &recordCommand();
const Command &pinCommand();
const Command &extractTextCommand();
const Command &saveCommand();
const Command &copyCommand();
const Command &pointerCommand();
// 打开标注工具。
Command toolCommand(const ToolSpec &spec);
// 不在工具栏上，用全局快捷键执行的功能。
QList<Command> globalCommands();
// 选好区域以后的全部功能，顺序和工具栏一致。显示鼠标指针不在工具栏上，排在最后，框选前也能用。
QList<Command> toolCommands();
QList<Command> outputCommands();

// F1 到 F35，不会打出文字。
inline bool isFunctionKey(int key)
{
    return key >= Qt::Key_F1 && key <= Qt::Key_F35;
}

// 截图界面里固定的按键，不能改，也不能留给别的功能用。
inline const QList<QKeySequence> kLeaveKeys{Qt::Key_Escape};
inline const QList<QKeySequence> kConfirmKeys{Qt::Key_Return, Qt::Key_Enter};
// 回到上一次和下一次截图，是键盘上印着 < 和 > 的键，按不按 Shift 都可以。
inline const QList<QKeySequence> kEarlierKeys{Qt::Key_Comma, Qt::ShiftModifier | Qt::Key_Comma};
inline const QList<QKeySequence> kLaterKeys{Qt::Key_Period, Qt::ShiftModifier | Qt::Key_Period};
// 恢复上次的选区，还没有选区时才有效。用户常常一开始截图就按，手快会连按几下，所以有选区以后也不能用来做别的。
inline const QList<QKeySequence> kRestoreKeys{Qt::Key_Space};
// Mac 键盘上的 delete 键在 Qt 里是 Backspace。
inline const QList<QKeySequence> kDeleteKeys{Qt::Key_Backspace, Qt::Key_Delete};

// 用户设置的快捷键，保存在 QSettings 里。
class Shortcuts : public QObject {
    Q_OBJECT

public:
    // 整个程序共用一份。
    static Shortcuts *shared();

    // 用户清除了快捷键时为空。
    QKeySequence shortcut(const Command &command) const;
    void setShortcut(const Command &command, const QKeySequence &shortcut);
    void restoreDefaults();
    // shortcut 已经用在哪里，command 自己不算。没有用到时为空。
    QString useOf(const QKeySequence &shortcut, const Command &command) const;

    // 新建执行 command 的动作，名称、图标和快捷键都按 command 设置，用户改了快捷键以后跟着变。
    // fixed 是另外几个固定的快捷键。
    QAction *createAction(const Command &command, QObject *parent, const QList<QKeySequence> &fixed = {}) const;

signals:
    void changed();

private:
    using QObject::QObject;
};

} // namespace stasis
