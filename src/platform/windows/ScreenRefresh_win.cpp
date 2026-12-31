#include "platform/ScreenRefresh.h"

#include <QGuiApplication>
#include <QScreen>
#include <QThread>
#include <QtGui/qscreen_platform.h>
#include <QtMath>

#include <dxgi.h>
#include <winrt/base.h>

#include <atomic>
#include <chrono>
#include <utility>

namespace stasis::platform {

namespace {

using namespace std::chrono_literals;
using std::chrono::steady_clock;

// 远程桌面这样没有真实显示器时找不到，返回空。
winrt::com_ptr<IDXGIOutput> outputOf(HMONITOR monitor)
{
    winrt::com_ptr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.put()))))
        return nullptr;
    // put() 要求指针是空的，所以每次用新的。
    for (UINT i = 0;; ++i) {
        winrt::com_ptr<IDXGIAdapter1> adapter;
        if (FAILED(factory->EnumAdapters1(i, adapter.put())))
            return nullptr;
        for (UINT j = 0;; ++j) {
            winrt::com_ptr<IDXGIOutput> output;
            if (FAILED(adapter->EnumOutputs(j, output.put())))
                break;
            DXGI_OUTPUT_DESC description;
            if (SUCCEEDED(output->GetDesc(&description)) && description.Monitor == monitor)
                return output;
        }
    }
}

// 等待屏幕刷新会占住整个线程，所以单独用一个。
class RefreshThread : public QThread {
public:
    explicit RefreshThread(std::function<void(int)> onRefresh)
        : m_onRefresh(std::move(onRefresh))
    {
        for (const QScreen *screen : QGuiApplication::screens()) {
            if (m_monitor && screen->refreshRate() <= m_rate)
                continue;
            m_monitor = screen->nativeInterface<QNativeInterface::QWindowsScreen>()->handle();
            m_rate = screen->refreshRate();
        }
        connect(this, &QThread::finished, this, &QObject::deleteLater);
        start(TimeCriticalPriority);
    }

    // 之后不再调用回调。线程等到下一次刷新才结束，主线程不等它。
    void stop() { m_stopped = true; }

protected:
    void run() override
    {
        const winrt::com_ptr<IDXGIOutput> output = outputOf(m_monitor);
        const winrt::handle timer{CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                         TIMER_MODIFY_STATE | SYNCHRONIZE)};
        // 单位是 100 纳秒，负数表示从现在算起。
        const LARGE_INTEGER interval{.QuadPart = -qRound64(1e7 / m_rate)};
        while (!m_stopped) {
            const auto asked = steady_clock::now();
            // 显示器休眠时不等刷新就马上返回，也不报错。不到 1 毫秒的都按没有等到处理，改用定时器。
            if (!output || FAILED(output->WaitForVBlank()) || steady_clock::now() - asked < 1ms) {
                SetWaitableTimer(timer.get(), &interval, 0, nullptr, nullptr, FALSE);
                WaitForSingleObject(timer.get(), INFINITE);
            }
            // 主线程还没有处理上一次，跳过这一次。
            if (m_isPending.exchange(true))
                continue;
            QMetaObject::invokeMethod(this, [this] {
                m_isPending = false;
                // 回调里可能停止监听，先留一份。
                const auto call = m_onRefresh;
                if (!m_stopped)
                    call(qCeil(1000 / m_rate));
            });
        }
    }

private:
    std::function<void(int)> m_onRefresh;
    HMONITOR m_monitor = nullptr;
    // 暂时一块屏幕都没有时，按最常见的走。
    qreal m_rate = 60;
    std::atomic<bool> m_isPending = false;
    std::atomic<bool> m_stopped = false;
};

class RefreshWatcher : public ScreenRefreshWatcher {
public:
    explicit RefreshWatcher(std::function<void(int)> onRefresh)
        : m_thread(new RefreshThread(std::move(onRefresh)))
    {
    }
    ~RefreshWatcher() override { m_thread->stop(); }

private:
    // 结束以后自己销毁。
    RefreshThread *m_thread;
};

} // namespace

std::unique_ptr<ScreenRefreshWatcher> watchScreenRefresh(std::function<void(int)> onRefresh)
{
    return std::make_unique<RefreshWatcher>(std::move(onRefresh));
}

} // namespace stasis::platform
