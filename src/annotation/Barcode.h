#pragma once

#include <QImage>
#include <QPointF>
#include <QSizeF>

#include <functional>
#include <optional>

namespace stasis::annotation {

// 盖住 size 大小的方框的条形码，不透明。scale 是一个逻辑像素画成几个图片像素。条纹的宽窄只由 seed 决定。
//
// 条纹之间是推算出来的背景。colorAt 返回画面上一点的颜色，坐标从方框的左上角算起，不能取色的地方返回空。
// 只取方框外面的颜色，盖住的内容不影响结果，所以从条形码推断不出原文。
QImage barcode(const QSizeF &size, qreal scale, quint32 seed,
               const std::function<std::optional<QRgb>(const QPointF &)> &colorAt);

} // namespace stasis::annotation
