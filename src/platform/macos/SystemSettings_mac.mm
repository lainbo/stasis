#include "platform/SystemSettings.h"

#include "platform/macos/PrivacyPage.h"

#include <QDesktopServices>
#include <QRect>
#include <QUrl>

#import <AppKit/AppKit.h>

namespace stasis::platform {

namespace {

NSRunningApplication *systemSettings()
{
    return [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.systempreferences"].firstObject;
}

} // namespace

void openPrivacyPage(const QString &page)
{
    QDesktopServices::openUrl(
        QUrl(QStringLiteral("x-apple.systempreferences:com.apple.preference.security?%1").arg(page)));
}

bool isSystemSettingsOpen()
{
    return systemSettings();
}

QRect systemSettingsArea()
{
    NSRunningApplication *app = systemSettings();
    QRectF area;
    // 从上到下排列。查询窗口的位置不需要权限。
    NSArray<NSDictionary *> *windows = CFBridgingRelease(CGWindowListCopyWindowInfo(
        kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
    for (NSDictionary *info in windows) {
        if ([info[(__bridge id)kCGWindowLayer] intValue] != kCGNormalWindowLevel)
            continue;
        if ([info[(__bridge id)kCGWindowOwnerPID] intValue] == app.processIdentifier) {
            CGRect bounds = CGRectZero;
            CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)info[(__bridge id)kCGWindowBounds],
                                                   &bounds);
            area |= QRectF::fromCGRect(bounds);
        } else if (!app.active && area.isEmpty()) {
            // 本程序启动后第一次显示窗口时，系统会把本程序切到前台，系统设置的窗口仍然在最上面。
            // 所以它不在前台时，再看有没有别的程序的窗口在它上面。
            return {};
        }
    }
    return area.toAlignedRect();
}

} // namespace stasis::platform
