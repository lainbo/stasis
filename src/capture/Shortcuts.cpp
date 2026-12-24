#include "capture/Shortcuts.h"

#include "capture/CaptureToolbar.h"
#include "capture/MouseKeys.h"
#include "capture/Tools.h"
#include "ui/Icon.h"

#include <QAction>
#include <QCoreApplication>
#include <QPointer>
#include <QSettings>

#include <utility>

namespace stasis {

namespace {

constexpr auto kGroup = "shortcuts";

// 默认的全局快捷键都要按住 Control 和 Option，Windows 上是 Ctrl 和 Alt。macOS 上 Qt 的 MetaModifier 对应 Control 键。
#ifdef Q_OS_MACOS
constexpr auto kGlobalModifiers = Qt::MetaModifier | Qt::AltModifier;
#else
constexpr auto kGlobalModifiers = Qt::ControlModifier | Qt::AltModifier;
#endif

QString settingsKeyOf(const Command &command)
{
    return QStringLiteral("%1/%2").arg(QLatin1StringView(kGroup), command.settingsKey);
}

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::Shortcuts", text);
}

} // namespace

const Command &captureCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("capture"),
        .name = tr("截图"),
        .icon = QStringLiteral(":/icons/tray.svg"),
        .defaultShortcut = kGlobalModifiers | Qt::Key_A,
        .detail = {},
        .isGlobal = true,
    };
    return command;
}

const Command &pinCopiedCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("pinCopied"),
        .name = tr("固定上次复制的截图"),
        .icon = QStringLiteral(":/icons/pin.svg"),
        .defaultShortcut = kGlobalModifiers | Qt::Key_V,
        .detail = {},
        .isGlobal = true,
    };
    return command;
}

const Command &longCaptureCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("longCapture"),
        .name = tr("长截图"),
        .icon = QStringLiteral(":/icons/scroll-capture.svg"),
        .defaultShortcut = Qt::Key_L,
        .detail = tr("滚动页面，拼成一张长图"),
    };
    return command;
}

const Command &recordCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("record"),
        .name = tr("录屏"),
        .icon = QStringLiteral(":/icons/record.svg"),
        .defaultShortcut = Qt::Key_R,
        .detail = tr("把选区或整块屏幕录成视频、GIF"),
    };
    return command;
}

const Command &pinCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("pin"),
        .name = tr("固定在屏幕"),
        .icon = QStringLiteral(":/icons/pin.svg"),
        .defaultShortcut = Qt::Key_F,
        .detail = tr("图片一直显示在其他窗口上面。也可以按鼠标中键"),
    };
    return command;
}

const Command &extractTextCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("extractText"),
        .name = tr("OCR 提取文字"),
        .icon = QStringLiteral(":/icons/copy-text.svg"),
        .defaultShortcut = Qt::Key_O,
        .detail = tr("图里的文字会复制到剪贴板"),
    };
    return command;
}

const Command &saveCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("save"),
        .name = tr("保存"),
        .icon = QStringLiteral(":/icons/save.svg"),
        .defaultShortcut = QKeySequence::Save,
        .detail = {},
    };
    return command;
}

const Command &copyCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("copy"),
        .name = tr("复制"),
        .icon = QStringLiteral(":/icons/copy.svg"),
        .defaultShortcut = QKeySequence::Copy,
        .detail = {},
    };
    return command;
}

const Command &pointerCommand()
{
    static const Command command{
        .settingsKey = QStringLiteral("pointer"),
        .name = tr("显示鼠标指针"),
        .icon = QStringLiteral(":/icons/pointer.svg"),
        .defaultShortcut = Qt::Key_QuoteLeft,
        .detail = {},
    };
    return command;
}

Command toolCommand(const ToolSpec &spec)
{
    return {
        .settingsKey = spec.settingsKey,
        .name = spec.name,
        .icon = spec.icon,
        .defaultShortcut = spec.defaultShortcut,
        .detail = {},
    };
}

QList<Command> globalCommands()
{
    return {captureCommand(), pinCopiedCommand()};
}

QList<Command> toolCommands()
{
    QList<Command> commands;
    for (const ToolSpec &spec : toolSpecs())
        commands.append(toolCommand(spec));
    return commands;
}

QList<Command> outputCommands()
{
    return {longCaptureCommand(), recordCommand(), pinCommand(),    extractTextCommand(),
            saveCommand(),        copyCommand(),   pointerCommand()};
}

Shortcuts *Shortcuts::shared()
{
    static const QPointer<Shortcuts> shortcuts = new Shortcuts(qApp);
    return shortcuts;
}

QKeySequence Shortcuts::shortcut(const Command &command) const
{
    const QVariant saved = QSettings().value(settingsKeyOf(command));
    return saved.isValid() ? QKeySequence(saved.toString(), QKeySequence::PortableText) : command.defaultShortcut;
}

void Shortcuts::setShortcut(const Command &command, const QKeySequence &shortcut)
{
    // 和默认的相同时不保存，以后改了默认值，没有改过的用户跟着变。
    if (shortcut == command.defaultShortcut)
        QSettings().remove(settingsKeyOf(command));
    else
        QSettings().setValue(settingsKeyOf(command), shortcut.toString(QKeySequence::PortableText));
    emit changed();
}

void Shortcuts::restoreDefaults()
{
    QSettings().remove(QLatin1StringView(kGroup));
    emit changed();
}

QString Shortcuts::useOf(const QKeySequence &shortcut, const Command &command) const
{
    if (MouseKeys::movesMouse(shortcut[0]))
        return tr("移动鼠标");
    for (const auto &[keys, use] : {
             std::pair(kConfirmKeys, copyCommand().name),
             std::pair(kEarlierKeys, tr("上一次截图")),
             std::pair(kLaterKeys, tr("下一次截图")),
             std::pair(kRestoreKeys, tr("恢复上次的选区")),
             std::pair(kDeleteKeys, tr("删除标注")),
             std::pair(QKeySequence::keyBindings(QKeySequence::Undo), tr("撤销")),
             std::pair(QKeySequence::keyBindings(QKeySequence::Redo), tr("重做")),
         }) {
        if (keys.contains(shortcut))
            return use;
    }
    // 显示鼠标指针在框选前也能用，不能占用放大镜和窗口识别的按键。其他功能选好区域以后才有效，不冲突。
    if (command.settingsKey == pointerCommand().settingsKey) {
        for (const auto &[key, use] : {
                 std::pair(Qt::Key_C, tr("复制颜色")),
                 std::pair(Qt::Key_P, tr("切换坐标的起点")),
                 std::pair(Qt::Key_Tab, tr("切换只识别窗口")),
             }) {
            if (shortcut == QKeySequence(key) || shortcut == QKeySequence(Qt::ShiftModifier | key))
                return use;
        }
    }
    for (const Command &other : globalCommands() + toolCommands() + outputCommands()) {
        if (other.settingsKey != command.settingsKey && this->shortcut(other) == shortcut)
            return other.name;
    }
    return {};
}

QAction *Shortcuts::createAction(const Command &command, QObject *parent, const QList<QKeySequence> &fixed) const
{
    auto *action = new QAction(ui::createIcon(command.icon), command.name, parent);
    // 一直按着时只执行一次，否则工具会反复打开又收起。
    action->setAutoRepeat(false);
    const auto update = [this, action, command, fixed] {
        QList<QKeySequence> keys = fixed;
        if (const QKeySequence own = shortcut(command); !own.isEmpty())
            keys.prepend(own);
        action->setShortcuts(keys);
        showShortcutInToolTip(action, command.detail);
    };
    update();
    connect(this, &Shortcuts::changed, action, update);
    return action;
}

} // namespace stasis
