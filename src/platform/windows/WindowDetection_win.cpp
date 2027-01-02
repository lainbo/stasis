#include "platform/WindowDetection.h"

#include "platform/windows/Displays.h"
#include "platform/windows/WindowMarks.h"
#include "platform/windows/WorkerCom.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QtConcurrentRun>

#include <dwmapi.h>
#include <uiautomation.h>
#include <windows.h>
#include <winrt/base.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string_view>

namespace stasis::platform {

namespace {

// 程序超过这么久没有响应就放弃这一次查询，单位是毫秒。
constexpr DWORD kResponseTimeout = 250;
// 往外找每一层最多用这么久。
constexpr std::chrono::milliseconds kWalkTime(100);

QRect toQRect(const RECT &rect)
{
    return {rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top};
}

bool isDesktop(HWND window)
{
    wchar_t name[16] = {};
    GetClassNameW(window, name, int(std::size(name)));
    return std::wstring_view(name) == L"Progman" || std::wstring_view(name) == L"WorkerW";
}

// 用户看得见，而且能用鼠标操作的窗口。有的程序在屏幕上铺着点击会穿过去的透明窗口，它们不是用户看到的窗口。
bool isShown(HWND window)
{
    if (!IsWindowVisible(window) || IsIconic(window) || GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TRANSPARENT)
        return false;
    // 别的虚拟桌面上的窗口和挂起的应用商店程序仍然算可见，但是看不到。
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    BYTE alpha = 255;
    DWORD flags = 0;
    GetLayeredWindowAttributes(window, nullptr, &alpha, &flags);
    return !cloaked && !(flags & LWA_ALPHA && alpha == 0) && !isDesktop(window);
}

// 窗口在这块显示器里的部分，单位是物理像素。不包括窗口四周用来缩放的透明边。
QRect visiblePart(HWND window, const Display &display)
{
    RECT frame{};
    DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame));
    return toQRect(frame) & display.pixels;
}

// 查找界面元素，在后台线程里使用，同一时间只查找一次。
class ElementLookup {
public:
    // window 里 pos 处从里到外每个元素的范围，单位都是全局逻辑像素。
    // 只问鼠标处最里层的元素，再沿着它往外找。不遍历窗口里的元素，所以元素再多，要问的次数也只和层数有关。
    QList<QRect> framesAt(const QRect &window, const QPoint &pos)
    {
        const QList<Display> displays = allDisplays();
        const auto display = std::ranges::find_if(
            displays, [&](const Display &candidate) { return candidate.toLogical(candidate.pixels).contains(pos); });
        if (display == displays.end())
            return {};
        auto element = elementAt(display->toPixels(pos));
        QList<QRect> frames;
        for (const QDeadlineTimer deadline(kWalkTime); element && !deadline.hasExpired();
             element = parentOf(element.get())) {
            RECT bounds{};
            element->get_CachedBoundingRectangle(&bounds);
            const QRect frame = toQRect(bounds);
            UIA_HWND handle = nullptr;
            element->get_CachedNativeWindowHandle(&handle);
            // 窗口和滚动区域会裁掉里面的元素超出它的部分。
            if (handle || scrolls(element.get())) {
                for (QRect &inner : frames)
                    inner &= frame;
            }
            // 浏览器的网页外面还有一层只错开一个像素的窗口，切换层级时看不出差别。
            if (frames.isEmpty() || !frames.last().adjusted(-1, -1, 1, 1).contains(frame))
                frames.append(frame);
            const auto current = static_cast<HWND>(handle);
            if (current && GetAncestor(current, GA_ROOT) == current) {
                // 开始菜单这类窗口在截图以后就关了，找到的是它下面的窗口里的元素。
                if (display->toLogicalInside(visiblePart(current, *display)) != window)
                    return {};
                break;
            }
        }
        for (QRect &frame : frames)
            frame = display->toLogical(frame);
        return frames;
    }

    // 正在让系统找出鼠标下面的元素。
    bool isHitTesting() const { return m_hitTesting; }

private:
    void prepare()
    {
        prepareWorkerCom();
        winrt::check_hresult(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER,
                                              IID_PPV_ARGS(m_automation.put())));
        m_automation->put_ConnectionTimeout(kResponseTimeout);
        m_automation->put_TransactionTimeout(kResponseTimeout);
        m_automation->get_RawViewWalker(m_walker.put());
        // 一次问完，每多问一次都要等程序回答。
        m_automation->CreateCacheRequest(m_request.put());
        for (const PROPERTYID property : {UIA_BoundingRectanglePropertyId, UIA_NativeWindowHandlePropertyId,
                                          UIA_IsScrollPatternAvailablePropertyId})
            m_request->AddProperty(property);
    }

    // 以管理员身份运行的程序不让普通程序读取，这时返回空。
    winrt::com_ptr<IUIAutomationElement> elementAt(const QPoint &pixel)
    {
        if (!m_automation)
            prepare();
        winrt::com_ptr<IUIAutomationElement> element;
        m_hitTesting = true;
        m_automation->ElementFromPointBuildCache({pixel.x(), pixel.y()}, m_request.get(), element.put());
        m_hitTesting = false;
        return element;
    }

    winrt::com_ptr<IUIAutomationElement> parentOf(IUIAutomationElement *element) const
    {
        winrt::com_ptr<IUIAutomationElement> parent;
        m_walker->GetParentElementBuildCache(element, m_request.get(), parent.put());
        return parent;
    }

    static bool scrolls(IUIAutomationElement *element)
    {
        VARIANT value{};
        element->GetCachedPropertyValue(UIA_IsScrollPatternAvailablePropertyId, &value);
        return value.vt == VT_BOOL && value.boolVal;
    }

    winrt::com_ptr<IUIAutomation2> m_automation;
    winrt::com_ptr<IUIAutomationTreeWalker> m_walker;
    winrt::com_ptr<IUIAutomationCacheRequest> m_request;
    std::atomic<bool> m_hitTesting = false;
};

class AutomationFinder : public ElementFinder, public QAbstractNativeEventFilter {
public:
    AutomationFinder() { qApp->installNativeEventFilter(this); }

    void find(const ScreenWindow &window, const QPoint &pos, std::function<void(QList<QRect>)> done) override
    {
        QtConcurrent::run([lookup = m_lookup, geometry = window.geometry, pos] {
            return lookup->framesAt(geometry, pos);
        }).then(&m_context, std::move(done));
    }

    // 截图窗口盖住了整块屏幕，系统查找时要让它透过去，才能找到下面的程序。
    // 系统在查找的线程里问每个窗口，鼠标的点击和移动不经过别的线程，仍然由截图窗口接收。
    bool nativeEventFilter(const QByteArray &, void *message, qintptr *result) override
    {
        if (static_cast<const MSG *>(message)->message != WM_NCHITTEST || !m_lookup->isHitTesting() || !InSendMessage())
            return false;
        *result = HTTRANSPARENT;
        return true;
    }

private:
    // 正在查找时销毁，也要等后台用完。
    std::shared_ptr<ElementLookup> m_lookup = std::make_shared<ElementLookup>();
    QObject m_context;
};

} // namespace

QList<ScreenWindow> visibleWindows()
{
    struct Search {
        QList<Display> displays = allDisplays();
        QList<ScreenWindow> windows;
    } search;
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            if (!isShown(window))
                return TRUE;
            DWORD processId = 0;
            GetWindowThreadProcessId(window, &processId);
            if (processId == GetCurrentProcessId()) {
                if (!GetPropW(window, kPinnedProperty) && !GetPropW(window, kNormalProperty))
                    return TRUE;
                processId = 0;
            }
            auto &[displays, windows] = *reinterpret_cast<Search *>(data);
            // 跨显示器的窗口，在每块显示器上各按它的缩放比例算。
            for (const Display &display : displays) {
                const QRect visible = visiblePart(window, display);
                // 有的程序在屏幕角落放着只有一个像素的窗口。
                if (visible.width() > display.scale && visible.height() > display.scale)
                    // 宁可少截一条边，也不带进窗口后面的内容。
                    windows.append({display.toLogicalInside(visible), processId});
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.windows;
}

bool hasElementAccess()
{
    return true;
}

void requestElementAccess()
{
}

bool mustAddForElementAccess()
{
    return false;
}

std::unique_ptr<ElementFinder> createElementFinder()
{
    return std::make_unique<AutomationFinder>();
}

} // namespace stasis::platform
