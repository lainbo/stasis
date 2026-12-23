#include "platform/LoginItem.h"

#import <ServiceManagement/ServiceManagement.h>

namespace stasis::platform {

LoginItem loginItem()
{
    switch (SMAppService.mainAppService.status) {
    case SMAppServiceStatusEnabled:
        return LoginItem::On;
    case SMAppServiceStatusRequiresApproval:
        return LoginItem::Denied;
    case SMAppServiceStatusNotRegistered:
    // 从来没有打开过时是这个。
    case SMAppServiceStatusNotFound:
        return LoginItem::Off;
    }
}

QString setLoginItem(bool on)
{
    SMAppService *service = SMAppService.mainAppService;
    NSError *error = nil;
    if (on ? [service registerAndReturnError:&error] : [service unregisterAndReturnError:&error])
        return {};
    return QString::fromNSString(error.localizedDescription);
}

void openLoginItemSettings()
{
    [SMAppService openSystemSettingsLoginItems];
}

} // namespace stasis::platform
