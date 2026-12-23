#include "platform/GlobalHotkey.h"

#include "platform/macos/KeyCodes.h"

#include <QHash>
#include <QKeyEvent>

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
    const OSStatus status = GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr,
                                              sizeof(hotkeyId), nullptr, &hotkeyId);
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
    const auto keyCode = carbonKeyCodes().constFind(combination.key());
    if (keyCode == carbonKeyCodes().cend())
        return false;

    const EventHotKeyID hotkeyId{kSignature, d->id};
    const OSStatus status = RegisterEventHotKey(*keyCode, carbonModifiers(combination.keyboardModifiers()), hotkeyId,
                                                GetApplicationEventTarget(), 0, &d->ref);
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

QKeySequence GlobalHotkey::shortcutOf(const QKeyEvent *event)
{
    // 方向键总是带有 KeypadModifier，小键盘的数字和上面一排的一样用。
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    auto key = Qt::Key(event->key());
    if (modifiers.testFlag(Qt::ShiftModifier) && !QChar::isLetter(char32_t(key)))
        key = carbonKeyCodes().key(event->nativeVirtualKey(), key);
    return QKeyCombination(modifiers, key);
}

} // namespace stasis::platform
