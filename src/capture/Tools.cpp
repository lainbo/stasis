#include "capture/Tools.h"

#include "annotation/LineAnnotation.h"
#include "annotation/Mosaic.h"
#include "annotation/NumberAnnotation.h"
#include "annotation/PenAnnotation.h"
#include "annotation/ShapeAnnotation.h"
#include "annotation/TextAnnotation.h"
#include "platform/Translation.h"
#include "ui/Colors.h"

#include <algorithm>
#include <utility>

namespace stasis {

namespace {

constexpr int kDefaultWidth = 4;
// 能盖住一行正文大小的文字。
constexpr int kDefaultHighlighterWidth = 16;
constexpr int kDefaultFontSize = 20;
constexpr int kDefaultNumberSize = 18;

} // namespace

QString ToolVariant::name() const
{
    return platform::tr(nameKey);
}

QString ToolSpec::name() const
{
    return platform::tr(nameKey);
}

const QList<ToolSpec> &toolSpecs()
{
    using annotation::ArrowAnnotation;
    using annotation::LineAnnotation;
    using annotation::NumberAnnotation;
    using annotation::ShapeAnnotation;
    using annotation::SpotlightAnnotation;
    using annotation::TextAnnotation;

    static const QList<ToolSpec> specs{
        {
            .tool = Tool::Arrow,
            .nameKey = QT_TR_NOOP("tool.arrow"),
            .icon = QStringLiteral(":/icons/arrow.svg"),
            .settingsKey = QStringLiteral("arrow"),
            .defaultShortcut = Qt::Key_1,
            // 顺序和 ArrowAnnotation::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.arrow.even"), QStringLiteral(":/icons/arrow.svg")},
                         {QT_TR_NOOP("tool.arrow.tapered"), QStringLiteral(":/icons/arrow-tapered.svg")}},
            .defaultStyle = {ui::kRed, kDefaultWidth, ArrowAnnotation::Uniform},
        },
        {
            .tool = Tool::Line,
            .nameKey = QT_TR_NOOP("tool.line"),
            .icon = QStringLiteral(":/icons/line.svg"),
            .settingsKey = QStringLiteral("line"),
            .defaultShortcut = Qt::Key_2,
            // 顺序和 LineAnnotation::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.line.straight"), QStringLiteral(":/icons/line.svg")},
                         {QT_TR_NOOP("tool.line.wavy"), QStringLiteral(":/icons/line-wavy.svg")}},
            .defaultStyle = {ui::kRed, kDefaultWidth, LineAnnotation::Straight},
        },
        {
            .tool = Tool::Rectangle,
            .nameKey = QT_TR_NOOP("tool.rectangle"),
            .icon = QStringLiteral(":/icons/rectangle.svg"),
            .settingsKey = QStringLiteral("rectangle"),
            .defaultShortcut = Qt::Key_3,
            // 顺序和 ShapeAnnotation::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.rectangle.outlined"), QStringLiteral(":/icons/rectangle.svg")},
                         {QT_TR_NOOP("tool.rectangle.filled"), QStringLiteral(":/icons/rectangle-filled.svg"), false}},
            .defaultStyle = {ui::kRed, kDefaultWidth, ShapeAnnotation::Outlined},
            .isShape = true,
            .hasCornerRadius = true,
        },
        {
            .tool = Tool::Ellipse,
            .nameKey = QT_TR_NOOP("tool.ellipse"),
            .icon = QStringLiteral(":/icons/ellipse.svg"),
            .settingsKey = QStringLiteral("ellipse"),
            .defaultShortcut = Qt::Key_4,
            // 顺序和 ShapeAnnotation::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.ellipse.outlined"), QStringLiteral(":/icons/ellipse.svg")},
                         {QT_TR_NOOP("tool.ellipse.filled"), QStringLiteral(":/icons/ellipse-filled.svg"), false}},
            .defaultStyle = {ui::kRed, kDefaultWidth, ShapeAnnotation::Outlined},
            .isShape = true,
        },
        {
            .tool = Tool::Spotlight,
            .nameKey = QT_TR_NOOP("tool.spotlight"),
            .icon = QStringLiteral(":/icons/spotlight.svg"),
            .settingsKey = QStringLiteral("spotlight"),
            .defaultShortcut = Qt::Key_5,
            // 顺序和 SpotlightAnnotation::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.spotlight.rectangle"), QStringLiteral(":/icons/rectangle.svg"), false},
                         {QT_TR_NOOP("tool.spotlight.ellipse"), QStringLiteral(":/icons/ellipse.svg"), false}},
            // 颜色和粗细用不到。
            .defaultStyle = {ui::kRed, kDefaultWidth, SpotlightAnnotation::Rectangle},
            .isShape = true,
            .hasColor = false,
        },
        {
            .tool = Tool::Text,
            .nameKey = QT_TR_NOOP("tool.text"),
            .icon = QStringLiteral(":/icons/text.svg"),
            .settingsKey = QStringLiteral("text"),
            .defaultShortcut = Qt::Key_6,
            // 顺序和 TextAnnotation::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.text.outlined"), QStringLiteral(":/icons/text-outlined.svg"), true, true},
                         {QT_TR_NOOP("tool.text.plain"), QStringLiteral(":/icons/text-plain.svg")}},
            .defaultStyle = {ui::kRed, kDefaultFontSize, TextAnnotation::WithOutline},
        },
        {
            .tool = Tool::Number,
            .nameKey = QT_TR_NOOP("tool.number"),
            .icon = QStringLiteral(":/icons/number-outlined.svg"),
            .settingsKey = QStringLiteral("number"),
            .defaultShortcut = Qt::Key_7,
            // 顺序和 NumberAnnotation::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.number.filled"), QStringLiteral(":/icons/number-filled.svg")},
                         {QT_TR_NOOP("tool.number.ringed"), QStringLiteral(":/icons/number-ringed.svg")},
                         {QT_TR_NOOP("tool.number.outlined"), QStringLiteral(":/icons/number-outlined.svg")},
                         {QT_TR_NOOP("tool.number.plain"), QStringLiteral(":/icons/number-plain.svg")},
                         {QT_TR_NOOP("tool.number.square"), QStringLiteral(":/icons/number-square.svg")}},
            .defaultStyle = {ui::kRed, kDefaultNumberSize, NumberAnnotation::Filled},
        },
        {
            .tool = Tool::Pen,
            .nameKey = QT_TR_NOOP("tool.pen"),
            .icon = QStringLiteral(":/icons/pen.svg"),
            .settingsKey = QStringLiteral("pen"),
            .defaultShortcut = Qt::Key_0,
            .variants = {{QT_TR_NOOP("tool.pen.solid"), QStringLiteral(":/icons/pen.svg")}},
            .defaultStyle = {ui::kRed, kDefaultWidth},
        },
        {
            .tool = Tool::Highlighter,
            .nameKey = QT_TR_NOOP("tool.highlighter"),
            .icon = QStringLiteral(":/icons/highlighter.svg"),
            .settingsKey = QStringLiteral("highlighter"),
            .defaultShortcut = Qt::Key_8,
            .variants = {{QT_TR_NOOP("tool.highlighter.solid"), QStringLiteral(":/icons/highlighter.svg")}},
            .defaultStyle = {ui::kHighlighterColor, kDefaultHighlighterWidth, LineAnnotation::Straight},
            // 系统指针不能和画面正片叠底，用半透明代替：看得清下面的文字，也认得出颜色。
            .cursorDotOpacity = 0.5,
            // 正片叠底时白色画不出来，黑色会盖住文字，所以不列出黑白两色。
            .presetColors = ui::kPresetColors,
        },
        {
            .tool = Tool::Mosaic,
            .nameKey = QT_TR_NOOP("tool.mosaic"),
            .icon = QStringLiteral(":/icons/mosaic.svg"),
            .settingsKey = QStringLiteral("mosaic"),
            .defaultShortcut = Qt::Key_9,
            // 顺序和 MosaicTextures::Variant 一致。
            .variants = {{QT_TR_NOOP("tool.mosaic.pixels"), QStringLiteral(":/icons/mosaic.svg"), false},
                         {QT_TR_NOOP("tool.mosaic.noise"), QStringLiteral(":/icons/noise.svg"), false},
                         {QT_TR_NOOP("tool.mosaic.barcode"), QStringLiteral(":/icons/barcode.svg"), false}},
            .defaultStyle = {ui::kBlue, 28, annotation::MosaicTextures::Pixels},
            .isShape = true,
            .hasCornerRadius = true,
            .hasColor = false,
            .presetColors = {ui::kPresetColors[0], ui::kPresetColors[1], ui::kRed, Qt::white, Qt::black},
        },
    };
    return specs;
}

const ToolSpec &toolSpec(Tool tool)
{
    return *std::ranges::find(toolSpecs(), tool, &ToolSpec::tool);
}

std::unique_ptr<annotation::Annotation> createAnnotation(Tool tool, const annotation::Style &style,
                                                         const QPointF &start,
                                                         std::shared_ptr<annotation::MosaicTextures> textures)
{
    switch (tool) {
    case Tool::Arrow:
        return std::make_unique<annotation::ArrowAnnotation>(style, start);
    case Tool::Line:
        return std::make_unique<annotation::LineAnnotation>(style, start);
    case Tool::Highlighter:
        return std::make_unique<annotation::HighlighterAnnotation>(style, start);
    case Tool::Rectangle:
        return std::make_unique<annotation::RectangleAnnotation>(style, start);
    case Tool::Ellipse:
        return std::make_unique<annotation::EllipseAnnotation>(style, start);
    case Tool::Mosaic:
        return std::make_unique<annotation::MosaicRectangle>(style, start, std::move(textures));
    case Tool::Spotlight:
        return std::make_unique<annotation::SpotlightAnnotation>(style, start);
    case Tool::Text:
        return std::make_unique<annotation::TextAnnotation>(style, start);
    case Tool::Number:
        return std::make_unique<annotation::NumberAnnotation>(style, start);
    case Tool::Pen:
        return std::make_unique<annotation::PenAnnotation>(style, start);
    }
    Q_UNREACHABLE_RETURN(nullptr);
}

Tool toolOf(const annotation::Annotation &annotation)
{
    if (dynamic_cast<const annotation::ArrowAnnotation *>(&annotation))
        return Tool::Arrow;
    // 荧光笔也是一种直线，要先于直线判断。
    if (dynamic_cast<const annotation::HighlighterAnnotation *>(&annotation))
        return Tool::Highlighter;
    if (dynamic_cast<const annotation::LineAnnotation *>(&annotation))
        return Tool::Line;
    if (dynamic_cast<const annotation::MosaicRectangle *>(&annotation))
        return Tool::Mosaic;
    if (dynamic_cast<const annotation::RectangleAnnotation *>(&annotation))
        return Tool::Rectangle;
    if (dynamic_cast<const annotation::EllipseAnnotation *>(&annotation))
        return Tool::Ellipse;
    if (dynamic_cast<const annotation::SpotlightAnnotation *>(&annotation))
        return Tool::Spotlight;
    if (dynamic_cast<const annotation::TextAnnotation *>(&annotation))
        return Tool::Text;
    if (dynamic_cast<const annotation::NumberAnnotation *>(&annotation))
        return Tool::Number;
    if (dynamic_cast<const annotation::PenAnnotation *>(&annotation))
        return Tool::Pen;
    Q_UNREACHABLE_RETURN({});
}

} // namespace stasis
