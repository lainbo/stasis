#pragma once

#import <AppKit/AppKit.h>

namespace stasis::platform {

// 贴图所在的层级。截图时按它从本程序的窗口里找出贴图。
inline constexpr NSWindowLevel kPinnedLevel = NSFloatingWindowLevel;

} // namespace stasis::platform
