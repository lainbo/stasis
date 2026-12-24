#pragma once

#include <QKeyCombination>

#include <functional>
#include <memory>

namespace stasis::platform {

// 正在进行的监听，销毁时停止，之后不再调用回调。
class KeyPressWatcher {
public:
    virtual ~KeyPressWatcher() = default;
};

// 用户在任何程序里按下按键时调用 onPress，在主线程调用。只是旁观，那个程序仍然会收到按键。
// 一直按着时只调用一次，单独按 ⌘ 这样的修饰键不调用。输入密码时 macOS 不提供按键，Windows 仍然提供。
std::unique_ptr<KeyPressWatcher> watchKeyPresses(std::function<void(QKeyCombination)> onPress);

// 有没有监听按键的权限。
bool hasKeyPressAccess();

// 向系统申请上面的权限，并打开系统设置里对应的权限页面。
void requestKeyPressAccess();

} // namespace stasis::platform
