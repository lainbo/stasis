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

NSArray<SCWindow *> *pinnedWindows(SCShareableContent *content)
{
    NSMutableArray<SCWindow *> *pinned = [NSMutableArray array];
    for (SCWindow *window in content.windows) {
        if (window.owningApplication.processID == getpid() && window.windowLayer == kPinnedLevel)
            [pinned addObject:window];
    }
    return pinned;
}

SCContentFilter *displayFilter(SCShareableContent *content, CGDirectDisplayID displayId,
                               NSArray<SCWindow *> *ownWindows)
{
    const pid_t pid = getpid();
    NSMutableArray<SCRunningApplication *> *ownApp = [NSMutableArray array];
    for (SCRunningApplication *app in content.applications) {
        if (app.processID == pid)
            [ownApp addObject:app];
    }
    for (SCDisplay *display in content.displays) {
        if (display.displayID == displayId)
            return [[SCContentFilter alloc] initWithDisplay:display
                                      excludingApplications:ownApp
                                           exceptingWindows:ownWindows];
    }
    return nil;
}

} // namespace stasis::platform
