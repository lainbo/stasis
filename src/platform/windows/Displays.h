#pragma once

#include <QList>
#include <QPoint>
#include <QRect>
#include <QString>

#include <windows.h>

namespace stasis::platform {

// 一块显示器。系统的坐标都是物理像素。Qt 的全局坐标里，每块显示器的左上角和系统的一样，从那里开始按它的缩放比例换算。
struct Display {
    HMONITOR handle;
    QRect pixels;
    qreal scale;

    // 换算成全局逻辑像素，带小数的边往外取整。
    QRect toLogical(const QRect &native) const;
    // 同上，往里取整。
    QRect toLogicalInside(const QRect &native) const;
    // 从全局逻辑像素换算回来。
    QPoint toPixels(const QPoint &logical) const;
};

// 可以在任何线程调用。
Display displayOf(HMONITOR monitor);
QList<Display> allDisplays();
// 比如 \\.\DISPLAY1。接上或断开任何一块显示器时，剩下的显示器句柄都会变，名字不变。已经断开时为空。
QString displayName(HMONITOR monitor);

} // namespace stasis::platform
