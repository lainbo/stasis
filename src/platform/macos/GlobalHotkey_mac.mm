#include "platform/GlobalHotkey.h"

#include <QHash>

#include <Carbon/Carbon.h>

namespace stasis::platform {

namespace {

constexpr OSType kSignature = 'STSS';

QHash<UInt32, GlobalHotkey *> &registeredHotkeys()
{
    static QHash<UInt32, GlobalHotkey *> hotkeys;
    return hotkeys;
}

OSStatus handleHotkeyEvent(EventHandlerCallRef, EventRef event, void *)
{
    EventHotKeyID hotkeyId;
    const OSStatus status = GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID,
                                              nullptr, sizeof(hotkeyId), nullptr, &hotkeyId);
    if (status != noErr || hotkeyId.signature != kSignature)
        return eventNotHandledErr;
    if (GlobalHotkey *hotkey = registeredHotkeys().value(hotkeyId.id))
        emit hotkey->activated();
    return noErr;
}

void installEventHandlerOnce()
{
    static const EventTypeSpec type{kEventClassKeyboard, kEventHotKeyPressed};
    [[maybe_unused]] static const OSStatus status =
        InstallApplicationEventHandler(&handleHotkeyEvent, 1, &type, nullptr, nullptr);
}

// Qt 在 macOS 上把 Command 键报告为 ControlModifier，把 Control 键报告为 MetaModifier。
UInt32 carbonModifiers(Qt::KeyboardModifiers modifiers)
{
    UInt32 result = 0;
    if (modifiers & Qt::ControlModifier)
        result |= cmdKey;
    if (modifiers & Qt::MetaModifier)
        result |= controlKey;
    if (modifiers & Qt::AltModifier)
        result |= optionKey;
    if (modifiers & Qt::ShiftModifier)
        result |= shiftKey;
    return result;
}

// 返回 Carbon 的虚拟键码，不支持的按键返回 -1。键码对应 ANSI 键盘上的位置。
int carbonKeyCode(Qt::Key key)
{
    static const QHash<int, int> codes{
        {Qt::Key_A, kVK_ANSI_A}, {Qt::Key_B, kVK_ANSI_B}, {Qt::Key_C, kVK_ANSI_C},
        {Qt::Key_D, kVK_ANSI_D}, {Qt::Key_E, kVK_ANSI_E}, {Qt::Key_F, kVK_ANSI_F},
        {Qt::Key_G, kVK_ANSI_G}, {Qt::Key_H, kVK_ANSI_H}, {Qt::Key_I, kVK_ANSI_I},
        {Qt::Key_J, kVK_ANSI_J}, {Qt::Key_K, kVK_ANSI_K}, {Qt::Key_L, kVK_ANSI_L},
        {Qt::Key_M, kVK_ANSI_M}, {Qt::Key_N, kVK_ANSI_N}, {Qt::Key_O, kVK_ANSI_O},
        {Qt::Key_P, kVK_ANSI_P}, {Qt::Key_Q, kVK_ANSI_Q}, {Qt::Key_R, kVK_ANSI_R},
        {Qt::Key_S, kVK_ANSI_S}, {Qt::Key_T, kVK_ANSI_T}, {Qt::Key_U, kVK_ANSI_U},
        {Qt::Key_V, kVK_ANSI_V}, {Qt::Key_W, kVK_ANSI_W}, {Qt::Key_X, kVK_ANSI_X},
        {Qt::Key_Y, kVK_ANSI_Y}, {Qt::Key_Z, kVK_ANSI_Z},
        {Qt::Key_0, kVK_ANSI_0}, {Qt::Key_1, kVK_ANSI_1}, {Qt::Key_2, kVK_ANSI_2},
        {Qt::Key_3, kVK_ANSI_3}, {Qt::Key_4, kVK_ANSI_4}, {Qt::Key_5, kVK_ANSI_5},
        {Qt::Key_6, kVK_ANSI_6}, {Qt::Key_7, kVK_ANSI_7}, {Qt::Key_8, kVK_ANSI_8},
        {Qt::Key_9, kVK_ANSI_9},
        {Qt::Key_F1, kVK_F1}, {Qt::Key_F2, kVK_F2}, {Qt::Key_F3, kVK_F3},
        {Qt::Key_F4, kVK_F4}, {Qt::Key_F5, kVK_F5}, {Qt::Key_F6, kVK_F6},
        {Qt::Key_F7, kVK_F7}, {Qt::Key_F8, kVK_F8}, {Qt::Key_F9, kVK_F9},
        {Qt::Key_F10, kVK_F10}, {Qt::Key_F11, kVK_F11}, {Qt::Key_F12, kVK_F12},
    };
    return codes.value(key, -1);
}

} // namespace

struct GlobalHotkey::Private {
    UInt32 id = 0;
    EventHotKeyRef ref = nullptr;
    QKeySequence shortcut;

    void unregister()
    {
        if (!ref)
            return;
        UnregisterEventHotKey(ref);
        ref = nullptr;
        shortcut = {};
    }
};

GlobalHotkey::GlobalHotkey(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Private>())
{
    static UInt32 nextId = 1;
    d->id = nextId++;
    registeredHotkeys().insert(d->id, this);
    installEventHandlerOnce();
}

GlobalHotkey::~GlobalHotkey()
{
    d->unregister();
    registeredHotkeys().remove(d->id);
}

bool GlobalHotkey::setShortcut(const QKeySequence &shortcut)
{
    d->unregister();
    if (shortcut.isEmpty())
        return false;

    const QKeyCombination combination = shortcut[0];
    const int keyCode = carbonKeyCode(combination.key());
    if (keyCode < 0)
        return false;

    const EventHotKeyID hotkeyId{kSignature, d->id};
    const OSStatus status = RegisterEventHotKey(UInt32(keyCode),
                                                carbonModifiers(combination.keyboardModifiers()),
                                                hotkeyId, GetApplicationEventTarget(), 0, &d->ref);
    if (status != noErr) {
        d->ref = nullptr;
        return false;
    }
    d->shortcut = QKeySequence(combination);
    return true;
}

QKeySequence GlobalHotkey::shortcut() const
{
    return d->shortcut;
}

} // namespace stasis::platform
