#include "platform/macos/BackgroundCursor.h"

#import <CoreGraphics/CoreGraphics.h>

// CoreGraphics 里没有公开的函数，很多程序用它在后台显示自己的指针。
extern "C" int CGSMainConnectionID();
extern "C" CGError CGSSetConnectionProperty(int connection, int target, CFStringRef key, CFTypeRef value);

namespace stasis::platform {

void allowCursorInBackground()
{
    CGSSetConnectionProperty(CGSMainConnectionID(), CGSMainConnectionID(), CFSTR("SetsCursorInBackground"),
                             kCFBooleanTrue);
}

} // namespace stasis::platform
