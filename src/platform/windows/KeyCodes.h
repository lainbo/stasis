#pragma once

#include <QHash>

#include <windows.h>

namespace stasis::platform {

// 不会打出字符的键和它的虚拟键码。会打出字符的跟着用户的键盘布局走，不在这里。
const QHash<Qt::Key, UINT> &keyCodes();

} // namespace stasis::platform
