#pragma once

#include <QImage>
#include <QObject>
#include <QRect>
#include <QString>

#include <windows.h>

#include <functional>
#include <vector>

#include <d3d11_4.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>

namespace stasis::platform {

// 截图、长截图和录屏共用：截取一块显示器，排除本程序自己的窗口。

// 截到的一帧画面，在显存里。留着它时，系统少一块内存放新的画面。
using CapturedFrame = winrt::Windows::Graphics::Capture::Direct3D11CaptureFrame;

// 正在截取的一块显示器，出错时抛出 winrt::hresult_error。
class MonitorCapture {
public:
    // 有新画面时在后台线程调用 onArrived，停止以后可能还会调用一次。
    MonitorCapture(HMONITOR monitor, bool showsCursor, const std::function<void()> &onArrived);
    ~MonitorCapture();

    // 单位是物理像素。
    QSize size() const;
    // 换成最新的画面，更早的丢掉。没有新画面时保持原样。
    void update();
    bool hasFrame() const { return m_frame != nullptr; }
    // 取走现在的画面。
    CapturedFrame takeFrame();
    // 显示器断开了，不会再有画面。
    bool isClosed() const;

private:
    QString m_display;
    winrt::Windows::Graphics::Capture::GraphicsCaptureItem m_item{nullptr};
    winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool m_pool{nullptr};
    winrt::Windows::Graphics::Capture::GraphicsCaptureSession m_session{nullptr};
    CapturedFrame m_frame{nullptr};
};

// 创建一次要几十毫秒，所以一直留着，更新显卡驱动以后重新创建。可以在任何线程调用。
winrt::com_ptr<ID3D11Device> graphicsDevice();

winrt::com_ptr<ID3D11Texture2D> textureOf(const CapturedFrame &frame);

// 从显存里读出 texture 的 area 这一块，单位是物理像素。
QImage readPixels(const winrt::com_ptr<ID3D11Texture2D> &texture, const QRect &area);

// 系统给出的原因。
QString reasonOf(const winrt::hresult_error &error);

// 让截到的画面里没有本程序的窗口，返回处理过的窗口。贴图可以留着。
std::vector<HWND> hideOwnWindows(bool includesPinned);
void showInCapture(const std::vector<HWND> &windows);

// 连续截取时让画面里没有本程序的窗口，包括之后才显示的。
class OwnWindowHider : public QObject {
public:
    explicit OwnWindowHider(bool includesPinned);
    ~OwnWindowHider() override;

    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool m_includesPinned;
    std::vector<HWND> m_hidden;
};

} // namespace stasis::platform
