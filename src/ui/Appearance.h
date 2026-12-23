#pragma once

#include <Qt>

namespace stasis::ui {

// 用户选的外观，保存在 QSettings 里。Unknown 是跟随系统。
Qt::ColorScheme savedColorScheme();
// 保存用户选的外观，马上生效。
void setColorScheme(Qt::ColorScheme scheme);
// 换成保存的外观，启动时调用。
void applySavedColorScheme();

// 现在是不是深色外观。
bool isDark();

} // namespace stasis::ui
