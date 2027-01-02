#pragma once

#import <AppKit/AppKit.h>

namespace stasis::platform {

// 贴图和授权步骤所在的层级。截图时按它从本程序的窗口里找出它们，设置这类普通窗口在系统默认的层级。
inline constexpr NSWindowLevel kPinnedLevel = NSFloatingWindowLevel;

} // namespace stasis::platform
