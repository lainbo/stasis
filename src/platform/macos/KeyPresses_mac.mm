#include "platform/KeyPresses.h"

#include "platform/macos/KeyCodes.h"

#include <QChar>
#include <QDesktopServices>
#include <QString>
#include <QUrl>

#include <optional>
#include <utility>

#import <AppKit/AppKit.h>

namespace stasis::platform {

namespace {

// Qt 在 macOS 上把 Command 键报告为 ControlModifier，把 Control 键报告为 MetaModifier。
Qt::KeyboardModifiers modifiersOf(NSEventModifierFlags flags)
{
    Qt::KeyboardModifiers modifiers;
    modifiers.setFlag(Qt::ControlModifier, flags & NSEventModifierFlagCommand);
    modifiers.setFlag(Qt::MetaModifier, flags & NSEventModifierFlagControl);
    modifiers.setFlag(Qt::AltModifier, flags & NSEventModifierFlagOption);
    modifiers.setFlag(Qt::ShiftModifier, flags & NSEventModifierFlagShift);
    return modifiers;
}

std::optional<Qt::Key> keyOf(NSEvent *event)
{
    // 按键上印的字符，跟着用户的键盘布局走。
    const QString character = QString::fromNSString([event charactersByApplyingModifiers:0]).toUpper();
    if (character.size() == 1 && character[0].isPrint())
        return Qt::Key(character[0].unicode());
    switch (event.keyCode) {
    case kVK_Escape:
        return Qt::Key_Escape;
    case kVK_ANSI_KeypadEnter:
        return Qt::Key_Enter;
    default:
        const Qt::Key key = carbonKeyCodes().key(event.keyCode);
        return key ? std::optional(key) : std::nullopt;
    }
}

class EventTap : public KeyPressWatcher {
public:
    explicit EventTap(std::function<void(QKeyCombination)> onPress)
        : m_onPress(std::move(onPress))
        , m_tap(CGEventTapCreate(kCGSessionEventTap, kCGTailAppendEventTap, kCGEventTapOptionListenOnly,
                                 CGEventMaskBit(kCGEventKeyDown), &EventTap::handle, this))
    {
        // 权限刚被收回时创建不了，这时收不到按键。
        if (!m_tap)
            return;
        m_source = CFMachPortCreateRunLoopSource(nullptr, m_tap, 0);
        CFRunLoopAddSource(CFRunLoopGetMain(), m_source, kCFRunLoopCommonModes);
    }

    ~EventTap() override
    {
        if (!m_tap)
            return;
        CFRunLoopRemoveSource(CFRunLoopGetMain(), m_source, kCFRunLoopCommonModes);
        CFMachPortInvalidate(m_tap);
        CFRelease(m_source);
        CFRelease(m_tap);
    }

private:
    static CGEventRef handle(CGEventTapProxy, CGEventType type, CGEventRef cgEvent, void *context)
    {
        auto *self = static_cast<EventTap *>(context);
        // 主线程忙了一会儿时，系统会停掉监听。
        if (type == kCGEventTapDisabledByTimeout) {
            CGEventTapEnable(self->m_tap, true);
            return cgEvent;
        }
        NSEvent *event = [NSEvent eventWithCGEvent:cgEvent];
        if (event.type != NSEventTypeKeyDown || event.isARepeat)
            return cgEvent;
        if (const auto key = keyOf(event))
            self->m_onPress(QKeyCombination(modifiersOf(event.modifierFlags), *key));
        return cgEvent;
    }

    std::function<void(QKeyCombination)> m_onPress;
    CFMachPortRef m_tap;
    CFRunLoopSourceRef m_source = nullptr;
};

} // namespace

std::unique_ptr<KeyPressWatcher> watchKeyPresses(std::function<void(QKeyCombination)> onPress)
{
    return std::make_unique<EventTap>(std::move(onPress));
}

bool hasKeyPressAccess()
{
    return CGPreflightListenEventAccess();
}

void requestKeyPressAccess()
{
    // 第一次调用时系统会把本程序加进权限列表，之后用户才能在系统设置里看到它。
    CGRequestListenEventAccess();
    QDesktopServices::openUrl(
        QUrl(QStringLiteral("x-apple.systempreferences:com.apple.preference.security?Privacy_ListenEvent")));
}

} // namespace stasis::platform
