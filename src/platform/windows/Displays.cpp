#include "platform/windows/Displays.h"

#include <shellscalingapi.h>

#include <cmath>

namespace stasis::platform {

QRect Display::toLogical(const QRect &native) const
{
    const QRect offset = native.translated(-pixels.topLeft());
    const QPoint topLeft(int(std::floor(offset.x() / scale)), int(std::floor(offset.y() / scale)));
    const QPoint end(int(std::ceil((offset.x() + offset.width()) / scale)),
                     int(std::ceil((offset.y() + offset.height()) / scale)));
    return QRect(topLeft, end - QPoint(1, 1)).translated(pixels.topLeft());
}

QRect Display::toLogicalInside(const QRect &native) const
{
    const QRect offset = native.translated(-pixels.topLeft());
    const QPoint topLeft(int(std::ceil(offset.x() / scale)), int(std::ceil(offset.y() / scale)));
    const QPoint end(int(std::floor((offset.x() + offset.width()) / scale)),
                     int(std::floor((offset.y() + offset.height()) / scale)));
    return QRect(topLeft, end - QPoint(1, 1)).translated(pixels.topLeft());
}

QPoint Display::toPixels(const QPoint &logical) const
{
    return pixels.topLeft() + ((logical - pixels.topLeft()).toPointF() * scale).toPoint();
}

Display displayOf(HMONITOR monitor)
{
    MONITORINFO info{.cbSize = sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    UINT dpi = USER_DEFAULT_SCREEN_DPI;
    UINT dpiY = 0;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpiY);
    const RECT &area = info.rcMonitor;
    return {monitor, QRect(QPoint(area.left, area.top), QPoint(area.right - 1, area.bottom - 1)),
            qreal(dpi) / USER_DEFAULT_SCREEN_DPI};
}

QList<Display> allDisplays()
{
    QList<Display> displays;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, RECT *, LPARAM list) -> BOOL {
            reinterpret_cast<QList<Display> *>(list)->append(displayOf(monitor));
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&displays));
    return displays;
}

QString displayName(HMONITOR monitor)
{
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    return GetMonitorInfoW(monitor, &info) ? QString::fromWCharArray(info.szDevice) : QString();
}

} // namespace stasis::platform
