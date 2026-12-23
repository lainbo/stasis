#pragma once

#include <QIcon>

namespace stasis::ui {

// 截图界面里的图标，path 是 resources/icons 里的 SVG。浅色外观下是深灰色，深色外观下是浅灰色，换外观时跟着变。
// 新增或修改图标按 需求与技术方案.md 第 6 节的图标设计规范绘制。
QIcon createIcon(const QString &path);

} // namespace stasis::ui
