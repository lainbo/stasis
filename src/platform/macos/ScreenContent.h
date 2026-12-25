#pragma once

#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

class QScreen;

namespace stasis::platform {

// 截图、长截图和录屏共用：找到要截取的显示器，排除本程序的工具栏等界面。

NSScreen *nativeScreen(QScreen *screen);
CGDirectDisplayID displayIdOf(NSScreen *screen);

// 截取一块显示器上的内容。本程序的窗口里只截取设置这类普通窗口，showsPinned 时还有贴图。
// 找不到这块显示器时返回 nil。
SCContentFilter *displayFilter(SCShareableContent *content, CGDirectDisplayID displayId, bool showsPinned);

} // namespace stasis::platform
