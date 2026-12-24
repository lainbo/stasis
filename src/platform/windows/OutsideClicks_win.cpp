#include "platform/OutsideClicks.h"

#include "platform/windows/Displays.h"

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QThread>

#include <windows.h>

#include <atomic>

namespace stasis::platform {

namespace {

struct ButtonEvent {
    Qt::MouseButton button;
    bool isPress;
};

bool isOwnWindowAt(POINT pos)
{
    DWORD processId = 0;
    GetWindowThreadProcessId(WindowFromPoint(pos), &processId);
    return processId == GetCurrentProcessId();
}

// 系统把每个鼠标事件都先交给这个线程，等它放行。单独用一个线程，主线程忙的时候鼠标也不会卡。
class ClickThread : public QThread {
public:
    ClickThread(std::function<void(Qt::MouseButton, const QPoint &)> onPress, const QRect &taken)
        : m_onPress(std::move(onPress))
        , m_taken(taken)
    {
        connect(this, &QThread::finished, this, &QObject::deleteLater);
        start(TimeCriticalPriority);
    }

    // 之后不再调用回调。拦下的键还按着时，等它松开再结束，否则下面的程序会只收到松开，弹出菜单。
    void stop()
    {
        m_stopped = true;
        if (!m_isHolding)
            quit();
    }

protected:
    void run() override
    {
        current = this;
        const HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, &ClickThread::onMouse, nullptr, 0);
        exec();
        UnhookWindowsHookEx(hook);
    }

private:
    static LRESULT CALLBACK onMouse(int code, WPARAM message, LPARAM data)
    {
        const bool taken =
            code == HC_ACTION && current->takes(UINT(message), reinterpret_cast<const MSLLHOOKSTRUCT *>(data)->pt);
        return taken ? 1 : CallNextHookEx(nullptr, code, message, data);
    }

    // 返回要不要拦下这个事件。
    bool takes(UINT message, POINT pos)
    {
        static const QHash<UINT, ButtonEvent> events{
            {WM_LBUTTONDOWN, {Qt::LeftButton, true}},   {WM_RBUTTONDOWN, {Qt::RightButton, true}},
            {WM_MBUTTONDOWN, {Qt::MiddleButton, true}}, {WM_RBUTTONUP, {Qt::RightButton, false}},
            {WM_MBUTTONUP, {Qt::MiddleButton, false}},
        };
        const auto event = events.constFind(message);
        if (event == events.cend())
            return false;
        if (!event->isPress) {
            const bool held = m_held.remove(event->button);
            m_isHolding = !m_held.isEmpty();
            if (m_stopped && !m_isHolding)
                quit();
            return held;
        }
        if (m_stopped || isOwnWindowAt(pos))
            return false;
        const Display display = displayOf(MonitorFromPoint(pos, MONITOR_DEFAULTTONEAREST));
        const QPoint logical = display.toLogical({QPoint(pos.x, pos.y), QSize(1, 1)}).topLeft();
        const bool taken = event->button != Qt::LeftButton && m_taken.contains(logical);
        if (taken) {
            m_held.insert(event->button);
            m_isHolding = true;
        }
        QMetaObject::invokeMethod(this, [this, button = event->button, logical] {
            // 回调里可能停止监听，先留一份。
            const auto call = m_onPress;
            if (!m_stopped)
                call(button, logical);
        });
        return taken;
    }

    static inline thread_local ClickThread *current = nullptr;
    std::function<void(Qt::MouseButton, const QPoint &)> m_onPress;
    QRect m_taken;
    // 拦下了按下、还没有松开的键。
    QSet<Qt::MouseButton> m_held;
    std::atomic<bool> m_isHolding = false;
    std::atomic<bool> m_stopped = false;
};

class ClickWatcher : public OutsideClickWatcher {
public:
    explicit ClickWatcher(ClickThread *thread)
        : m_thread(thread)
    {
    }
    ~ClickWatcher() override { m_thread->stop(); }

private:
    // 结束以后自己销毁。
    ClickThread *m_thread;
};

} // namespace

std::unique_ptr<OutsideClickWatcher> watchOutsideClicks(std::function<void(Qt::MouseButton, const QPoint &)> onPress,
                                                        const QRect &taken)
{
    return std::make_unique<ClickWatcher>(new ClickThread(std::move(onPress), taken));
}

// 右键已经拦下，下面的程序不会弹出菜单。
void closeOutsideMenus()
{
}

} // namespace stasis::platform
