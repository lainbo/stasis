#include "platform/macos/ScreenContent.h"

#include "platform/macos/WindowLevels.h"

#include <QScreen>
#include <QtGui/qscreen_platform.h>

#include <unistd.h>

namespace stasis::platform {

NSScreen *nativeScreen(QScreen *screen)
{
    return screen->nativeInterface<QNativeInterface::QCocoaScreen>()->nativeScreen();
}

CGDirectDisplayID displayIdOf(NSScreen *screen)
{
    return [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
}

SCContentFilter *displayFilter(SCShareableContent *content, CGDirectDisplayID displayId, bool showsPinned)
{
    const pid_t pid = getpid();
    NSMutableArray<SCRunningApplication *> *ownApp = [NSMutableArray array];
    for (SCRunningApplication *app in content.applications) {
        if (app.processID == pid)
            [ownApp addObject:app];
    }
    NSMutableArray<SCWindow *> *shown = [NSMutableArray array];
    for (SCWindow *window in content.windows) {
        const NSInteger level = window.windowLayer;
        if (window.owningApplication.processID == pid
            && (level == NSNormalWindowLevel || (showsPinned && level == kPinnedLevel)))
            [shown addObject:window];
    }
    for (SCDisplay *display in content.displays) {
        if (display.displayID == displayId)
            return [[SCContentFilter alloc] initWithDisplay:display
                                      excludingApplications:ownApp
                                           exceptingWindows:shown];
    }
    return nil;
}

} // namespace stasis::platform
