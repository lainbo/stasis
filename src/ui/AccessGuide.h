#pragma once

namespace stasis::ui {

// 要用户在系统设置里允许的权限。
enum class Access { Screen, KeyPresses, Elements };

// 打开系统设置里 access 的页面以后调用。在系统设置的窗口旁边显示要依次点哪里，跟着窗口移动，不挡住它。
// 换到别的程序时收起，用户点了叉或者关掉系统设置以后消失。只有一块，再次调用时从头开始。
void showAccessGuide(Access access);

} // namespace stasis::ui
