#pragma once

class QString;

namespace stasis::ui {

// 提示框的按钮文字用中文。macOS 的提示框不显示窗口标题，所以 title 作为醒目的主文字。

// 显示一条警告。
void showWarning(const QString &title, const QString &detail);

// 问用户要不要继续，继续的按钮上写着 action。用户点了它返回 true，点“取消”或按 Esc 返回 false。
bool confirm(const QString &title, const QString &detail, const QString &action);

} // namespace stasis::ui
