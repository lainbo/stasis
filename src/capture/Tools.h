#pragma once

#include "annotation/Style.h"
#include "ui/Colors.h"

#include <QColor>
#include <QKeySequence>
#include <QList>
#include <QPointF>
#include <QString>

#include <memory>

namespace stasis {

namespace annotation {
class Annotation;
class MosaicTextures;
} // namespace annotation

// 标注工具。
enum class Tool { Arrow, Line, Pen, Highlighter, Rectangle, Ellipse, Spotlight, Mosaic, Text, Number };

// 工具的一种样式，在二级菜单里显示成一个按钮。
struct ToolVariant {
    // 名称在 translations/ 里的键。
    const char *nameKey;
    QString icon;
    // 有没有粗细可以调，文字和序号调的是字号。实心的图形和聚光灯没有线条。
    bool hasWidth = true;
    // 有没有描边。有的话，鼠标停在按钮上时展开调描边的三级菜单。
    bool hasOutline = false;

    QString name() const;
};

// 一种工具的说明：名称、图标、默认的快捷键、可选样式和默认样式。
struct ToolSpec {
    Tool tool;
    const char *nameKey;
    QString icon;
    // 保存这个工具的样式和快捷键时用的名字，不随界面文字变化。
    QString settingsKey;
    QKeySequence defaultShortcut;
    // 下标就是 annotation::Style::variant。只有一种时二级菜单不显示样式按钮。
    QList<ToolVariant> variants;
    annotation::Style defaultStyle;
    // 是不是从一个角拖到对角画出来的形状。
    bool isShape = false;
    // 鼠标指针中间圆点的不透明度，形状没有圆点。
    qreal cursorDotOpacity = 1;
    // 能不能调圆角。
    bool hasCornerRadius = false;
    // 默认样式有没有颜色可以选。
    bool hasColor = true;
    // 二级菜单里排在默认颜色后面的常用色。
    QList<QColor> presetColors = ui::kPresetColorsWithBlackAndWhite;

    QString name() const;
};

// 所有工具的说明，顺序和默认的工具栏一致。
const QList<ToolSpec> &toolSpecs();
const ToolSpec &toolSpec(Tool tool);

// 用 tool 和 style 从 start 开始画一个新标注。
std::unique_ptr<annotation::Annotation> createAnnotation(Tool tool, const annotation::Style &style,
                                                         const QPointF &start,
                                                         std::shared_ptr<annotation::MosaicTextures> textures);
// 画出 annotation 的工具。
Tool toolOf(const annotation::Annotation &annotation);

} // namespace stasis
