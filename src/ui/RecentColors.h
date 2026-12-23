#pragma once

#include <QColor>
#include <QList>

namespace stasis::ui {

// 最近用过的自定义颜色，从新到旧。保存在 QSettings 里，所有工具共用。
QList<QColor> recentColors();
// 把 color 放到最前面，已经有的只换位置。放不下时去掉最早的。
void addRecentColor(const QColor &color);

} // namespace stasis::ui
