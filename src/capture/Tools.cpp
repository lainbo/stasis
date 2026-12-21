#include "capture/Tools.h"

#include "annotation/LineAnnotation.h"
#include "ui/Colors.h"

#include <QCoreApplication>

#include <algorithm>

namespace stasis {

namespace {

constexpr int kDefaultWidth = 4;
// 能盖住一行正文大小的文字。
constexpr int kDefaultHighlighterWidth = 16;

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::Tools", text);
}

} // namespace

const QList<ToolSpec> &toolSpecs()
{
    using annotation::ArrowAnnotation;
    using annotation::LineAnnotation;

    // 第一次调用时才建立，这时已经有 QApplication，界面文字可以翻译。
    static const QList<ToolSpec> specs{
        {
            .tool = Tool::Arrow,
            .name = tr("箭头"),
            .icon = QStringLiteral(":/icons/arrow.svg"),
            .settingsKey = QStringLiteral("arrow"),
            // 顺序和 ArrowAnnotation::Variant 一致。
            .variants = {{tr("等宽箭头"), QStringLiteral(":/icons/arrow.svg")},
                         {tr("渐细箭头"), QStringLiteral(":/icons/arrow-tapered.svg")}},
            .defaultStyle = {ui::kPrimaryColor, kDefaultWidth, ArrowAnnotation::Uniform},
        },
        {
            .tool = Tool::Line,
            .name = tr("直线"),
            .icon = QStringLiteral(":/icons/line.svg"),
            .settingsKey = QStringLiteral("line"),
            // 顺序和 LineAnnotation::Variant 一致。
            .variants = {{tr("直线"), QStringLiteral(":/icons/line.svg")},
                         {tr("波浪线"), QStringLiteral(":/icons/line-wavy.svg")}},
            .defaultStyle = {ui::kPrimaryColor, kDefaultWidth, LineAnnotation::Straight},
        },
        {
            .tool = Tool::Highlighter,
            .name = tr("荧光笔"),
            .icon = QStringLiteral(":/icons/highlighter.svg"),
            .settingsKey = QStringLiteral("highlighter"),
            .variants = {{tr("荧光笔"), QStringLiteral(":/icons/highlighter.svg")}},
            .defaultStyle = {ui::kHighlighterColor, kDefaultHighlighterWidth, LineAnnotation::Straight},
            // 系统指针不能和画面正片叠底，用半透明代替：看得清下面的文字，也认得出颜色。
            .cursorDotOpacity = 0.5,
        },
    };
    return specs;
}

const ToolSpec &toolSpec(Tool tool)
{
    return *std::ranges::find(toolSpecs(), tool, &ToolSpec::tool);
}

std::unique_ptr<annotation::Annotation> createAnnotation(Tool tool, const annotation::Style &style,
                                                         const QPointF &start)
{
    switch (tool) {
    case Tool::Arrow:
        return std::make_unique<annotation::ArrowAnnotation>(style, start);
    case Tool::Line:
        return std::make_unique<annotation::LineAnnotation>(style, start);
    case Tool::Highlighter:
        return std::make_unique<annotation::HighlighterAnnotation>(style, start);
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
    Q_UNREACHABLE_RETURN({});
}

} // namespace stasis
