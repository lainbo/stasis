#include "platform/Relaunch.h"

#import <Foundation/Foundation.h>

namespace stasis::platform {

void launchNewInstance()
{
    // 本进程还没结束，不加 -n 时系统只会切换到它，不会启动新的。
    [NSTask launchedTaskWithExecutableURL:[NSURL fileURLWithPath:@"/usr/bin/open"]
                                arguments:@[ @"-n", NSBundle.mainBundle.bundlePath ]
                                    error:nil
                       terminationHandler:nil];
}

} // namespace stasis::platform
