#pragma once

#include <QHash>

#include <Carbon/Carbon.h>

namespace stasis::platform {

// 全局快捷键支持的按键和它的 Carbon 虚拟键码。键码对应 ANSI 键盘上的位置。
const QHash<Qt::Key, UInt32> &carbonKeyCodes();

} // namespace stasis::platform
