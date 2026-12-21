#include "capture/ToolState.h"

#include <QAction>
#include <QActionGroup>
#include <QIcon>
#include <QSettings>

#include <algorithm>

namespace stasis {

namespace {

constexpr auto kColorKey = "color";
constexpr auto kWidthKey = "width";
constexpr auto kVariantKey = "variant";
constexpr auto kCornerRadiusKey = "cornerRadius";
constexpr auto kDimmingKey = "dimming";

constexpr int kDefaultDimming = 35;

QString settingsGroup(const ToolSpec &spec)
{
    return QStringLiteral("annotation/") + spec.settingsKey;
}

// 设置文件可能被手动改过，或者来自样式更少的旧版本，读出的值不合理时用默认值。
annotation::Style loadStyle(const ToolSpec &spec)
{
    QSettings settings;
    settings.beginGroup(settingsGroup(spec));
    const annotation::Style &defaults = spec.defaultStyle;
    const QColor color = QColor::fromString(settings.value(kColorKey).toString());
    const int width = settings.value(kWidthKey, defaults.width).toInt();
    const int variant = settings.value(kVariantKey, defaults.variant).toInt();
    const int cornerRadius = settings.value(kCornerRadiusKey, defaults.cornerRadius).toInt();
    return {
        .color = color.isValid() ? color : defaults.color,
        .width = std::clamp(width, annotation::kMinWidth, annotation::kMaxWidth),
        .variant = variant >= 0 && variant < spec.variants.size() ? variant : defaults.variant,
        .cornerRadius = std::clamp(cornerRadius, 0, annotation::kMaxCornerRadius),
    };
}

void saveStyle(const ToolSpec &spec, const annotation::Style &style)
{
    QSettings settings;
    settings.beginGroup(settingsGroup(spec));
    settings.setValue(kColorKey, style.color.name());
    settings.setValue(kWidthKey, style.width);
    settings.setValue(kVariantKey, style.variant);
    if (spec.hasCornerRadius)
        settings.setValue(kCornerRadiusKey, style.cornerRadius);
}

int clampDimming(int dimming)
{
    return std::clamp(dimming, 0, annotation::kMaxDimming);
}

} // namespace

ToolState::ToolState(QObject *parent)
    : QObject(parent)
{
    QSettings settings;
    settings.beginGroup(settingsGroup(toolSpec(Tool::Spotlight)));
    m_dimming = clampDimming(settings.value(kDimmingKey, kDefaultDimming).toInt());

    auto *actionGroup = new QActionGroup(this);
    actionGroup->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    for (const ToolSpec &spec : toolSpecs()) {
        m_styles[spec.tool] = loadStyle(spec);

        auto *action = new QAction(QIcon(spec.icon), spec.name, this);
        action->setCheckable(true);
        action->setActionGroup(actionGroup);
        connect(action, &QAction::toggled, this, [this, tool = spec.tool](bool checked) {
            if (checked)
                setTool(tool);
            else if (m_tool == tool)
                setTool(std::nullopt);
        });
        m_actions[spec.tool] = action;
    }
}

void ToolState::setTool(std::optional<Tool> tool)
{
    if (tool == m_tool)
        return;
    m_tool = tool;
    if (tool)
        action(*tool)->setChecked(true);
    emit toolChanged();
}

void ToolState::setStyle(const annotation::Style &style)
{
    annotation::Style &current = m_styles.at(*m_tool);
    if (style == current)
        return;
    current = style;
    saveStyle(toolSpec(*m_tool), style);
    emit styleChanged();
}

void ToolState::setColor(const QColor &color)
{
    annotation::Style style = this->style();
    style.color = color;
    setStyle(style);
}

void ToolState::setWidth(int width)
{
    if (!variant().hasWidth)
        return;
    annotation::Style style = this->style();
    style.width = std::clamp(width, annotation::kMinWidth, annotation::kMaxWidth);
    setStyle(style);
}

void ToolState::setCornerRadius(int radius)
{
    annotation::Style style = this->style();
    style.cornerRadius = radius;
    setStyle(style);
}

void ToolState::setVariant(int variant)
{
    annotation::Style style = this->style();
    style.variant = variant;
    setStyle(style);
}

void ToolState::setDimming(int dimming)
{
    m_dimming = clampDimming(dimming);
    QSettings settings;
    settings.beginGroup(settingsGroup(toolSpec(Tool::Spotlight)));
    settings.setValue(kDimmingKey, m_dimming);
    emit dimmingChanged();
}

} // namespace stasis
