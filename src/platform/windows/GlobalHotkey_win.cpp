#include "platform/GlobalHotkey.h"

#include "platform/windows/KeyCodes.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QHash>
#include <QKeyEvent>

#include <windows.h>

namespace stasis::platform {

namespace {

// 不支持时返回 0。
UINT keyCodeOf(Qt::Key key)
{
    if ((key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9))
        return UINT(key);
    if (key < Qt::Key_Escape) {
        // 低 8 位是按键，这个布局打不出这个字符时全是 1。
        const SHORT code = VkKeyScanW(WCHAR(key));
        return code == -1 ? 0 : LOBYTE(code);
    }
    return keyCodes().value(key);
}

UINT nativeModifiers(Qt::KeyboardModifiers modifiers)
{
    // 一直按着时只触发一次。
    UINT result = MOD_NOREPEAT;
    if (modifiers & Qt::ControlModifier)
        result |= MOD_CONTROL;
    if (modifiers & Qt::AltModifier)
        result |= MOD_ALT;
    if (modifiers & Qt::ShiftModifier)
        result |= MOD_SHIFT;
    if (modifiers & Qt::MetaModifier)
        result |= MOD_WIN;
    return result;
}

// 系统把按下快捷键的通知发到注册它的线程，不属于任何窗口。
class HotkeyFilter : public QAbstractNativeEventFilter {
public:
    HotkeyFilter() { qApp->installNativeEventFilter(this); }

    bool nativeEventFilter(const QByteArray &, void *message, qintptr *) override
    {
        const auto *msg = static_cast<const MSG *>(message);
        if (msg->message != WM_HOTKEY)
            return false;
        if (GlobalHotkey *hotkey = hotkeys.value(int(msg->wParam)))
            emit hotkey->activated();
        return true;
    }

    QHash<int, GlobalHotkey *> hotkeys;
};

HotkeyFilter &filter()
{
    static HotkeyFilter filter;
    return filter;
}

} // namespace

struct GlobalHotkey::Private {
    int id = 0;
    QKeySequence shortcut;

    void unregister()
    {
        if (!shortcut.isEmpty())
            UnregisterHotKey(nullptr, id);
        shortcut = {};
    }
};

GlobalHotkey::GlobalHotkey(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Private>())
{
    static int nextId = 1;
    d->id = nextId++;
    filter().hotkeys.insert(d->id, this);
}

GlobalHotkey::~GlobalHotkey()
{
    d->unregister();
    filter().hotkeys.remove(d->id);
}

bool GlobalHotkey::setShortcut(const QKeySequence &shortcut)
{
    d->unregister();
    if (shortcut.isEmpty())
        return false;
    const QKeyCombination combination = shortcut[0];
    const UINT code = keyCodeOf(combination.key());
    if (code == 0 || !RegisterHotKey(nullptr, d->id, nativeModifiers(combination.keyboardModifiers()), code))
        return false;
    d->shortcut = QKeySequence(combination);
    return true;
}

QKeySequence GlobalHotkey::shortcut() const
{
    return d->shortcut;
}

QKeySequence GlobalHotkey::shortcutOf(const QKeyEvent *event)
{
    // 小键盘的数字和上面一排的一样用。
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    auto key = Qt::Key(event->key());
    if (key == Qt::Key_Backtab)
        key = Qt::Key_Tab;
    if (modifiers.testFlag(Qt::ShiftModifier) && key < Qt::Key_Escape) {
        // 不按 Shift 时这个键打出的字符，最高位表示它要和下一个键组合。
        const QChar character(char16_t(MapVirtualKeyW(event->nativeVirtualKey(), MAPVK_VK_TO_CHAR) & 0x7fff));
        if (character.isPrint())
            key = Qt::Key(character.toUpper().unicode());
    }
    return QKeyCombination(modifiers, key);
}

} // namespace stasis::platform
