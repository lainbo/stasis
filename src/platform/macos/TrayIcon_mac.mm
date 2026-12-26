#include "platform/TrayIcon.h"

#include <QIcon>
#include <QResource>
#include <QSystemTrayIcon>

#import <AppKit/AppKit.h>

namespace stasis::platform {

namespace {

NSStatusBarButton *findButton(NSView *view)
{
    if ([view isKindOfClass:NSStatusBarButton.class])
        return static_cast<NSStatusBarButton *>(view);
    for (NSView *child in view.subviews) {
        if (NSStatusBarButton *button = findButton(child))
            return button;
    }
    return nil;
}

// 菜单栏的深浅变化时系统会重新画，每次画的时候再选颜色。
NSImage *coloredImage(const QString &path)
{
    const QByteArray source = QResource(path).uncompressedData();
    return [NSImage imageWithSize:NSMakeSize(18, 18)
                          flipped:NO
                   drawingHandler:^BOOL(NSRect rect) {
                       const bool isDark = [[NSAppearance.currentDrawingAppearance
                           bestMatchFromAppearancesWithNames:@[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]]
                           isEqualToString:NSAppearanceNameDarkAqua];
                       // 不透明度和系统给单色图标着色时用的一样，开始和停止录屏时外圈的深浅不变。
                       QByteArray svg = source;
                       svg.replace("\"black\"", isDark ? "\"white\" opacity=\"0.9\"" : "\"black\" opacity=\"0.85\"");
                       [[[NSImage alloc] initWithData:svg.toNSData()] drawInRect:rect];
                       return YES;
                   }];
}

} // namespace

void setTrayIcon(QSystemTrayIcon *tray, const QString &path, bool isMask)
{
    if (isMask) {
        QIcon icon(path);
        icon.setIsMask(true);
        tray->setIcon(icon);
        return;
    }
    // QSystemTrayIcon 只能整张图跟着菜单栏变色，或者整张图不变，所以直接换掉它的按钮上的图片。
    for (NSWindow *window in NSApp.windows)
        findButton(window.contentView).image = coloredImage(path);
}

} // namespace stasis::platform
