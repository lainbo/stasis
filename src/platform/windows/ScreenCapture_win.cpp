#include "platform/ScreenCapture.h"

#include "platform/Translation.h"
#include "platform/windows/Displays.h"
#include "platform/windows/ScreenContent.h"
#include "platform/windows/WinRtError.h"
#include "platform/windows/WorkerCom.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QThreadPool>

#include <dwmapi.h>

#include <atomic>
#include <chrono>
#include <semaphore>
#include <thread>
#include <utility>
#include <vector>

namespace stasis::platform {

namespace {

// 系统一开始截取就会给出第一帧，超过这么久说明截不到。
constexpr std::chrono::seconds kFrameTimeout(2);

struct Target {
    QRect geometry;
    qreal scale;
    HMONITOR monitor;
};

// 有新画面时叫醒等待的线程。停止截取时可能还在通知，所以两边各拿一份。
using Signal = std::shared_ptr<std::counting_semaphore<>>;

// 截取一块显示器的第一帧。
class FirstFrame {
public:
    FirstFrame(HMONITOR monitor, bool showsCursor)
        : m_capture(monitor, showsCursor, [arrived = m_arrived] { arrived->release(); })
    {
    }

    QSize size() const { return m_capture.size(); }
    // 等这一帧到了，读出 area 这一块。一直没有到时为空。
    QImage read(const QRect &area)
    {
        if (!m_arrived->try_acquire_for(kFrameTimeout))
            return {};
        m_capture.update();
        return readPixels(textureOf(m_capture.takeFrame()), area);
    }

private:
    Signal m_arrived = std::make_shared<std::counting_semaphore<>>(0);
    MonitorCapture m_capture;
};

// 鼠标周围的一块在显示器里的位置，单位是物理像素。鼠标离这块屏幕很远时为空。
QRect pointerAreaOn(HMONITOR monitor)
{
    const Display display = displayOf(monitor);
    POINT mouse{};
    GetCursorPos(&mouse);
    const int reach = qRound(kPointerReach * display.scale);
    const QRect area(mouse.x - reach, mouse.y - reach, reach * 2, reach * 2);
    return (area & display.pixels).translated(-display.pixels.topLeft());
}

ScreenCaptureResult capture(const QList<Target> &targets)
{
    prepareWorkerCom();
    ScreenCaptureResult result;
    result.windows = visibleWindows();
    try {
        // 全部开始以后再逐个等，几块屏幕截到的是同一时刻。
        std::vector<std::unique_ptr<FirstFrame>> screens;
        // 鼠标附近的屏幕另外截一张带指针的。输入光标这样的指针会反转底下的颜色，只有系统画得出来。
        std::vector<std::unique_ptr<FirstFrame>> pointers;
        std::vector<QRect> pointerAreas;
        for (const Target &target : targets) {
            const QRect area = pointerAreaOn(target.monitor);
            pointerAreas.push_back(area);
            screens.push_back(std::make_unique<FirstFrame>(target.monitor, false));
            pointers.push_back(area.isEmpty() ? nullptr : std::make_unique<FirstFrame>(target.monitor, true));
        }
        for (size_t i = 0; i < screens.size(); ++i) {
            QImage image = screens[i]->read({{}, screens[i]->size()});
            if (image.isNull())
                return {.error = tr("没能截到屏幕画面，请再截一次。")};
            image.setDevicePixelRatio(targets[qsizetype(i)].scale);
            image.setColorSpace(QColorSpace::SRgb);
            ImagePatch pointer;
            if (pointers[i])
                pointer = {pointers[i]->read(pointerAreas[i]), pointerAreas[i].topLeft()};
            result.frames.append({targets[qsizetype(i)].geometry, std::move(image), pointer});
        }
    } catch (const winrt::hresult_error &error) {
        return {.error = tr("没能截到屏幕画面，请再截一次。系统给出的原因：%1").arg(reasonOf(error))};
    }
    return result;
}

// 换滚动方向时先开始新的截取再停止旧的，两次共用一个，窗口不会在中间又出现在画面里。
std::shared_ptr<OwnWindowHider> ownWindowHider()
{
    static std::weak_ptr<OwnWindowHider> current;
    auto hider = current.lock();
    if (!hider) {
        hider = std::make_shared<OwnWindowHider>(true);
        current = hider;
    }
    return hider;
}

// 在单独的线程里连续截取，画面交给主线程处理。
class DisplayStream : public ScreenStream {
public:
    // area 是显示器里的一块，单位是物理像素。
    DisplayStream(const Display &display, const QRect &area, std::function<void(const QImage &)> onFrame,
                  std::function<void(const QString &)> onError)
        : m_state(std::make_shared<State>(std::move(onFrame), std::move(onError)))
        , m_thread([state = m_state, display, area] { run(state, display, area); })
    {
    }

    ~DisplayStream() override
    {
        m_state->isStopped = true;
        m_state->wake->release();
        m_thread.join();
    }

private:
    struct State {
        std::function<void(const QImage &)> onFrame;
        std::function<void(const QString &)> onError;
        // 有新画面、主线程处理完上一帧和停止时，叫醒截取的线程。
        Signal wake = std::make_shared<std::counting_semaphore<>>(0);
        std::atomic<bool> isStopped = false;
        // 主线程还没有处理完上一帧。这期间只记下最新的画面，不会越积越多。
        std::atomic<bool> isDelivering = false;
    };

    static void run(const std::shared_ptr<State> &state, const Display &display, const QRect &area)
    {
        prepareWorkerCom();
        try {
            // 等桌面重画一次，画面里才没有本程序的窗口。
            DwmFlush();
            MonitorCapture capture(display.handle, false, [wake = state->wake] { wake->release(); });
            while (true) {
                state->wake->acquire();
                if (state->isStopped)
                    return;
                capture.update();
                if (state->isDelivering || !capture.hasFrame())
                    continue;
                QImage image = readPixels(textureOf(capture.takeFrame()), area);
                image.setDevicePixelRatio(display.scale);
                image.setColorSpace(QColorSpace::SRgb);
                state->isDelivering = true;
                QMetaObject::invokeMethod(qApp, [state, image] {
                    if (!state->isStopped)
                        state->onFrame(image);
                    state->isDelivering = false;
                    state->wake->release();
                });
            }
        } catch (const winrt::hresult_error &error) {
            const QString text = tr("截取中断了，已经拼好的部分还能保存。原因：%1").arg(reasonOf(error));
            QMetaObject::invokeMethod(qApp, [state, text] {
                if (!state->isStopped)
                    state->onError(text);
            });
        }
    }

    std::shared_ptr<OwnWindowHider> m_hider = ownWindowHider();
    std::shared_ptr<State> m_state;
    std::thread m_thread;
};

} // namespace

bool hasScreenCaptureAccess()
{
    return true;
}

void requestScreenCaptureAccess()
{
}

void prepareScreenCapture()
{
    QThreadPool::globalInstance()->start([] {
        try {
            graphicsDevice();
        } catch (const winrt::hresult_error &) {
            // 截图时会再创建一次，还是不行时告诉用户原因。
        }
    });
}

QRect placeOnDesktop(const ScreenFrame &frame)
{
    // 屏幕左上角的位置是物理像素，大小是逻辑像素。
    return {(QPointF(frame.geometry.topLeft()) / frame.image.devicePixelRatio()).toPoint(), frame.geometry.size()};
}

bool canJoin(const ScreenFrame &first, const ScreenFrame &second)
{
    return first.image.devicePixelRatio() == second.image.devicePixelRatio();
}

QColorSpace screenColorSpace(QScreen *)
{
    return QColorSpace::SRgb;
}

void captureScreens(const QList<QScreen *> &screens, std::function<void(ScreenCaptureResult)> done)
{
    QList<Target> targets;
    for (const QScreen *screen : screens)
        targets.append({screen->geometry(), screen->devicePixelRatio(),
                        screen->nativeInterface<QNativeInterface::QWindowsScreen>()->handle()});
    QThreadPool::globalInstance()->start([targets, done = std::move(done), hidden = hideOwnWindows(false)] {
        const ScreenCaptureResult result = capture(targets);
        QMetaObject::invokeMethod(qApp, [result, done, hidden] {
            showInCapture(hidden);
            done(result);
        });
    });
}

std::unique_ptr<ScreenStream> startScreenStream(const QRect &area, std::function<void(const QImage &)> onFrame,
                                                std::function<void(const QString &)> onError)
{
    const QScreen *screen = QGuiApplication::screenAt(area.center());
    const Display display = displayOf(screen->nativeInterface<QNativeInterface::QWindowsScreen>()->handle());
    const QPoint start = display.toPixels(area.topLeft());
    const QPoint end = display.toPixels(area.topLeft() + QPoint(area.width(), area.height()));
    const QRect pixels = QRect(start, end - QPoint(1, 1)) & display.pixels;
    return std::make_unique<DisplayStream>(display, pixels.translated(-display.pixels.topLeft()), std::move(onFrame),
                                           std::move(onError));
}

} // namespace stasis::platform
