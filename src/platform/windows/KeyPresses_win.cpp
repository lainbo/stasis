#include "platform/KeyPresses.h"

#include "platform/windows/KeyCodes.h"

#include <QThread>

#include <utility>

namespace stasis::platform {

namespace {

Qt::KeyboardModifiers currentModifiers()
{
    const auto isDown = [](int code) { return GetAsyncKeyState(code) < 0; };
    Qt::KeyboardModifiers modifiers;
    modifiers.setFlag(Qt::ControlModifier, isDown(VK_CONTROL));
    modifiers.setFlag(Qt::MetaModifier, isDown(VK_LWIN) || isDown(VK_RWIN));
    modifiers.setFlag(Qt::AltModifier, isDown(VK_MENU));
    modifiers.setFlag(Qt::ShiftModifier, isDown(VK_SHIFT));
    return modifiers;
}

// 单独的修饰键和没有名字的键返回 Qt::Key(0)。
Qt::Key keyOf(UINT code)
{
    if (code == VK_ESCAPE)
        return Qt::Key_Escape;
    // 键盘上回车键印的是 Enter。
    if (code == VK_RETURN)
        return Qt::Key_Enter;
    if (const Qt::Key key = keyCodes().key(code))
        return key;
    // 按键上印的字符，跟着用户正在使用的程序的键盘布局走。最高位表示它要和下一个键组合。
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
    const QChar character(char16_t(MapVirtualKeyExW(code, MAPVK_VK_TO_CHAR, layout) & 0x7fff));
    return character.isPrint() ? Qt::Key(character.toUpper().unicode()) : Qt::Key(0);
}

// 系统把每个按键都先交给这个线程，等它放行。单独用一个线程，主线程忙的时候打字也不会卡。
class KeyThread : public QThread, public KeyPressWatcher {
public:
    explicit KeyThread(std::function<void(QKeyCombination)> onPress)
        : m_onPress(std::move(onPress))
    {
        start(TimeCriticalPriority);
    }

    ~KeyThread() override
    {
        quit();
        wait();
    }

protected:
    void run() override
    {
        current = this;
        const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &KeyThread::onKey, nullptr, 0);
        exec();
        UnhookWindowsHookEx(hook);
    }

private:
    static LRESULT CALLBACK onKey(int code, WPARAM message, LPARAM data)
    {
        if (code == HC_ACTION && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN))
            current->press(reinterpret_cast<const KBDLLHOOKSTRUCT *>(data)->vkCode);
        return CallNextHookEx(nullptr, code, message, data);
    }

    void press(UINT code)
    {
        // 系统在这之后才更新按键的状态，已经按下说明是一直按着时的重复。
        if (GetAsyncKeyState(int(code)) < 0)
            return;
        if (const Qt::Key key = keyOf(code))
            QMetaObject::invokeMethod(this, [this, keys = currentModifiers() | key] { m_onPress(keys); });
    }

    static inline thread_local KeyThread *current = nullptr;
    std::function<void(QKeyCombination)> m_onPress;
};

} // namespace

std::unique_ptr<KeyPressWatcher> watchKeyPresses(std::function<void(QKeyCombination)> onPress)
{
    return std::make_unique<KeyThread>(std::move(onPress));
}

bool hasKeyPressAccess()
{
    return true;
}

void requestKeyPressAccess()
{
}

} // namespace stasis::platform
