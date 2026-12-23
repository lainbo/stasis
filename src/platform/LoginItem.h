#pragma once

#include <QString>

namespace stasis::platform {

// 登录系统以后自动启动 Stasis。用户也可以在系统设置里改，所以每次都问系统，不另外保存。
enum class LoginItem {
    Off,
    On,
    // 用户在系统设置里关掉了，只能在那里重新打开。
    Denied,
};

LoginItem loginItem();

// 打开或关闭，返回失败的原因，成功时为空。
QString setLoginItem(bool on);

// 打开系统设置里管理登录项的页面。
void openLoginItemSettings();

} // namespace stasis::platform
