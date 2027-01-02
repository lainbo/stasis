#pragma once

class QRect;

namespace stasis::platform {

// 系统设置有没有打开。
bool isSystemSettingsOpen();

// 系统设置的窗口连同从里面弹出的窗口，在屏幕上一共占多大，单位是全局逻辑像素。它不在最前面时为空。
QRect systemSettingsArea();

} // namespace stasis::platform
