#pragma once

class QString;

namespace stasis::ui {

// 显示一条警告，按钮文字用中文。macOS 的提示框不显示窗口标题，所以 title 作为醒目的主文字。
void showWarning(const QString &title, const QString &detail);

} // namespace stasis::ui
