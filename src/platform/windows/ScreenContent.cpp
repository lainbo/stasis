#include "platform/windows/ScreenContent.h"

#include "platform/windows/Displays.h"
#include "platform/windows/WindowMarks.h"

#include <QCoreApplication>
#include <QEvent>
#include <QWidget>

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <utility>

namespace stasis::platform {

namespace {

using namespace winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
using winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;

// 每次从显存里读这么多行。显卡驱动会一直留着读取用的缓冲，一次读整屏时 5K 屏幕要多占 56 MB。
constexpr UINT kRowsPerCopy = 256;

// 不让截图里出现这个窗口。
bool hideFromCapture(HWND window, bool includesPinned)
{
    return (includesPinned || !GetPropW(window, kPinnedProperty))
        && SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE);
}

} // namespace

winrt::com_ptr<ID3D11Device> graphicsDevice()
{
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    static winrt::com_ptr<ID3D11Device> device;
    if (!device || device->GetDeviceRemovedReason() != S_OK) {
        device = nullptr;
        winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                               D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                               device.put(), nullptr, nullptr));
        // 换滚动方向时，新旧两次连续截取的线程会同时用它。
        device.as<ID3D11Multithread>()->SetMultithreadProtected(TRUE);
    }
    return device;
}

MonitorCapture::MonitorCapture(HMONITOR monitor, bool showsCursor, const std::function<void()> &onArrived)
    : m_display(displayName(monitor))
{
    winrt::com_ptr<::IInspectable> inspectable;
    winrt::check_hresult(
        CreateDirect3D11DeviceFromDXGIDevice(graphicsDevice().as<IDXGIDevice>().get(), inspectable.put()));
    winrt::check_hresult(
        winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>()->CreateForMonitor(
            monitor, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(m_item)));
    // 正在读一帧时，另一个缓冲接收下一帧。
    m_pool = Direct3D11CaptureFramePool::CreateFreeThreaded(
        inspectable.as<IDirect3DDevice>(), DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, m_item.Size());
    m_pool.FrameArrived([onArrived](const auto &, const auto &) { onArrived(); });
    m_session = m_pool.CreateCaptureSession(m_item);
    m_session.IsCursorCaptureEnabled(showsCursor);
    // Windows 10 不能去掉屏幕四周的黄色边框。
    if (winrt::Windows::Foundation::Metadata::ApiInformation::IsPropertyPresent(
            winrt::name_of<GraphicsCaptureSession>(), L"IsBorderRequired"))
        m_session.IsBorderRequired(false);
    m_session.StartCapture();
}

MonitorCapture::~MonitorCapture()
{
    m_session.Close();
    m_pool.Close();
}

QSize MonitorCapture::size() const
{
    return {m_item.Size().Width, m_item.Size().Height};
}

void MonitorCapture::update()
{
    while (const CapturedFrame next = m_pool.TryGetNextFrame())
        m_frame = next;
}

bool MonitorCapture::isClosed() const
{
    // 显示器断开时，GraphicsCaptureItem 不发 Closed 通知。
    return std::ranges::none_of(allDisplays(),
                                [&](const Display &display) { return displayName(display.handle) == m_display; });
}

CapturedFrame MonitorCapture::takeFrame()
{
    return std::exchange(m_frame, nullptr);
}

winrt::com_ptr<ID3D11Texture2D> textureOf(const CapturedFrame &frame)
{
    winrt::com_ptr<ID3D11Texture2D> texture;
    winrt::check_hresult(
        frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(
            IID_PPV_ARGS(texture.put())));
    return texture;
}

QImage readPixels(const winrt::com_ptr<ID3D11Texture2D> &texture, const QRect &area)
{
    // 先复制到程序能读的缓冲。
    D3D11_TEXTURE2D_DESC description;
    texture->GetDesc(&description);
    QImage image(area.size(), QImage::Format_RGB32);
    description.Width = UINT(area.width());
    description.Height = std::min(UINT(area.height()), kRowsPerCopy);
    description.Usage = D3D11_USAGE_STAGING;
    description.BindFlags = 0;
    description.MiscFlags = 0;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::com_ptr<ID3D11Device> device;
    texture->GetDevice(device.put());
    winrt::com_ptr<ID3D11Texture2D> buffer;
    winrt::check_hresult(device->CreateTexture2D(&description, nullptr, buffer.put()));
    winrt::com_ptr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.put());
    const auto left = UINT(area.x());
    for (UINT row = 0; row < UINT(area.height()); row += kRowsPerCopy) {
        const UINT rows = std::min(kRowsPerCopy, UINT(area.height()) - row);
        const UINT top = UINT(area.y()) + row;
        const D3D11_BOX box{left, top, 0, left + description.Width, top + rows, 1};
        context->CopySubresourceRegion(buffer.get(), 0, 0, 0, 0, texture.get(), 0, &box);
        D3D11_MAPPED_SUBRESOURCE pixels;
        winrt::check_hresult(context->Map(buffer.get(), 0, D3D11_MAP_READ, 0, &pixels));
        for (UINT y = 0; y < rows; ++y)
            std::memcpy(image.scanLine(int(row + y)),
                        static_cast<const uchar *>(pixels.pData) + size_t(y) * pixels.RowPitch,
                        size_t(description.Width) * 4);
        context->Unmap(buffer.get(), 0);
    }
    return image;
}

QString reasonOf(const winrt::hresult_error &error)
{
    return QString::fromWCharArray(error.message().c_str());
}

std::vector<HWND> hideOwnWindows(bool includesPinned)
{
    std::vector<HWND> windows;
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM list) -> BOOL {
            if (IsWindowVisible(window))
                reinterpret_cast<std::vector<HWND> *>(list)->push_back(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    std::erase_if(windows, [includesPinned](HWND window) { return !hideFromCapture(window, includesPinned); });
    return windows;
}

void showInCapture(const std::vector<HWND> &windows)
{
    for (const HWND window : windows)
        SetWindowDisplayAffinity(window, WDA_NONE);
}

OwnWindowHider::OwnWindowHider(bool includesPinned)
    : m_includesPinned(includesPinned)
    , m_hidden(hideOwnWindows(includesPinned))
{
    qApp->installEventFilter(this);
}

OwnWindowHider::~OwnWindowHider()
{
    showInCapture(m_hidden);
}

// 窗口在屏幕上出现之前，Qt 先发送 Show 事件。
bool OwnWindowHider::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Show && watched->isWidgetType()) {
        const auto *widget = static_cast<const QWidget *>(watched);
        if (const auto window = widget->isWindow() ? reinterpret_cast<HWND>(widget->winId()) : nullptr;
            window && hideFromCapture(window, m_includesPinned))
            m_hidden.push_back(window);
    }
    return false;
}

} // namespace stasis::platform
