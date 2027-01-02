#include "platform/SystemSettings.h"

#include <QRect>

namespace stasis::platform {

// Windows 上截图、识别元素和显示按键都不用授权，没有要引导的步骤。
bool isSystemSettingsOpen()
{
    return false;
}

QRect systemSettingsArea()
{
    return {};
}

} // namespace stasis::platform
