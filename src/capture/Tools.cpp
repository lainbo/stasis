#include "capture/Tools.h"

#include "annotation/LineAnnotation.h"
#include "ui/Colors.h"

#include <QCoreApplication>

#include <algorithm>

namespace stasis {

namespace {

constexpr int kDefaultWidth = 4;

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
    }
    Q_UNREACHABLE_RETURN(nullptr);
}

Tool toolOf(const annotation::Annotation &annotation)
{
    if (dynamic_cast<const annotation::ArrowAnnotation *>(&annotation))
        return Tool::Arrow;
    if (dynamic_cast<const annotation::LineAnnotation *>(&annotation))
        return Tool::Line;
    Q_UNREACHABLE_RETURN({});
}

} // namespace stasis
