#pragma once

#include <QIcon>

namespace stasis::ui {

// 截图界面里的图标，path 是 resources/icons 里的 SVG。浅色外观下是深灰色，深色外观下是浅灰色，换外观时跟着变。
//
// 画布、颜色、透明度和可以用的元素由 scripts/lint.py 检查，新增或修改图标时还要做到：
// - 手写 SVG，不用外部的图标库。线宽 2，两端和转角都是圆的，外框的圆角是 2 到 2.5，坐标用整数或 .5。
// - 主体在 3 到 21 之间。圆形的直径 18 到 19，方形的边长 17，看起来才一样大。
// - 画具体的东西，或者点了以后的效果，不用会认错的符号，比如保存画成向下的箭头就像下载。
// - 标注样式的图标和画到截图上的效果一致。同一类功能用相同的外框，排在一起的要一眼分得清。
// - 在界面上是 20×20，按这个大小在浅色和深色外观下各看一遍。细节的线宽 1.5 到 1.8，线条之间至少空 1.5，不会粘在一起。
// - 每种语言的 README 里都写了一些图标的样子，改了图标要一起改。
QIcon createIcon(const QString &path);

// icon 换一种颜色：线条和实心的部分是 line，实心里面的细节是 inside。icon 是 createIcon() 创建的。
QIcon recolored(const QIcon &icon, const QColor &line, const QColor &inside);

} // namespace stasis::ui
