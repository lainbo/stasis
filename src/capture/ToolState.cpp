#include "capture/ToolState.h"

#include "annotation/Mosaic.h"
#include "annotation/NumberAnnotation.h"
#include "annotation/TextAnnotation.h"
#include "capture/Shortcuts.h"
#include "capture/ToolbarLayout.h"
#include "config/Setting.h"

#include <QAction>
#include <QActionGroup>
#include <QFontDatabase>

#include <algorithm>
#include <utility>

namespace stasis {

namespace {

QStringList toolNames()
{
    QStringList names;
    for (const ToolSpec &spec : toolSpecs())
        names.append(spec.settingsKey);
    return names;
}

const config::SettingGroup<QString> kColor("annotation/%1/color", toolNames);
const config::SettingGroup<int> kWidth("annotation/%1/width", toolNames);
const config::SettingGroup<int> kVariant("annotation/%1/variant", toolNames);
const config::SettingGroup<int> kCornerRadius("annotation/%1/cornerRadius", toolNames);
const config::SettingGroup<int> kBlockSize("annotation/%1/blockSize", toolNames);
const config::SettingGroup<bool> kBrush("annotation/%1/brush", toolNames);
const config::SettingGroup<QString> kFontFamily("annotation/%1/fontFamily", toolNames);
const config::SettingGroup<int> kOutlineWidth("annotation/%1/outlineWidth", toolNames);
const config::SettingGroup<QString> kOutlineColor("annotation/%1/outlineColor", toolNames);
const config::SettingGroup<int> kNumbering("annotation/%1/numbering", toolNames);
const config::SettingGroup<int> kDimming("annotation/%1/dimming", toolNames);

constexpr int kDefaultDimming = 35;

// 粗细调的是不是字号。
bool hasFontSize(Tool tool)
{
    return tool == Tool::Text || tool == Tool::Number;
}

int minWidthOf(Tool tool)
{
    return hasFontSize(tool) ? annotation::kMinFontSize : annotation::kMinWidth;
}

int maxWidthOf(Tool tool)
{
    if (hasFontSize(tool))
        return annotation::kMaxFontSize;
    return tool == Tool::Mosaic ? annotation::kMaxBrushWidth : annotation::kMaxWidth;
}

// 设置文件可能被手动改过，或者来自样式更少的旧版本，读出的值不合理时用默认值。
annotation::Style loadStyle(const ToolSpec &spec)
{
    const QString &tool = spec.settingsKey;
    const annotation::Style &defaults = spec.defaultStyle;
    const QColor color = QColor::fromString(kColor.saved(tool).value_or(QString()));
    const int width = kWidth.saved(tool).value_or(defaults.width);
    const int blockSize = kBlockSize.saved(tool).value_or(defaults.blockSize);
    const int variant = kVariant.saved(tool).value_or(defaults.variant);
    const int cornerRadius = kCornerRadius.saved(tool).value_or(defaults.cornerRadius);
    const QString fontFamily = kFontFamily.saved(tool).value_or(QString());
    const int outlineWidth = kOutlineWidth.saved(tool).value_or(defaults.outlineWidth);
    const QColor outlineColor = QColor::fromString(kOutlineColor.saved(tool).value_or(QString()));
    const int numbering = kNumbering.saved(tool).value_or(defaults.numbering);
    return {
        .color = color.isValid() ? color : defaults.color,
        .width = std::clamp(width, minWidthOf(spec.tool), maxWidthOf(spec.tool)),
        .variant = variant >= 0 && variant < spec.variants.size() ? variant : defaults.variant,
        .cornerRadius = std::clamp(cornerRadius, 0, annotation::kMaxCornerRadius),
        .blockSize = std::clamp(blockSize, annotation::kMinBlockSize, annotation::kMaxBlockSize),
        // 以前选的字体可能已经卸载。
        .fontFamily = QFontDatabase::hasFamily(fontFamily) ? fontFamily : QString(),
        .outlineWidth = std::clamp(outlineWidth, annotation::kMinOutlineWidth, annotation::kMaxOutlineWidth),
        .outlineColor = outlineColor.isValid() ? outlineColor : defaults.outlineColor,
        .numbering = numbering >= 0 && numbering < int(annotation::kNumberings.size()) ? numbering : defaults.numbering,
    };
}

void saveStyle(const ToolSpec &spec, const annotation::Style &style)
{
    const QString &tool = spec.settingsKey;
    kColor.save(tool, style.color.name());
    kWidth.save(tool, style.width);
    kVariant.save(tool, style.variant);
    if (spec.tool == Tool::Mosaic)
        kBlockSize.save(tool, style.blockSize);
    if (spec.tool == Tool::Text) {
        kFontFamily.save(tool, style.fontFamily);
        kOutlineWidth.save(tool, style.outlineWidth);
        kOutlineColor.save(tool, style.outlineColor.name());
    }
    if (spec.tool == Tool::Number)
        kNumbering.save(tool, style.numbering);
    if (spec.hasCornerRadius)
        kCornerRadius.save(tool, style.cornerRadius);
}

int clampDimming(int dimming)
{
    return std::clamp(dimming, 0, annotation::kMaxDimming);
}

} // namespace

ToolState::ToolState(QObject *parent)
    : QObject(parent)
    , m_actionGroup(new QActionGroup(this))
{
    m_brush = kBrush.saved(toolSpec(Tool::Mosaic).settingsKey).value_or(false);
    m_dimming = clampDimming(kDimming.saved(toolSpec(Tool::Spotlight).settingsKey).value_or(kDefaultDimming));

    m_actionGroup->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    for (const ToolSpec &spec : toolSpecs()) {
        m_styles[spec.tool] = loadStyle(spec);

        QAction *action = Shortcuts::shared()->createAction(toolCommand(spec), this);
        action->setCheckable(true);
        action->setActionGroup(m_actionGroup);
        connect(action, &QAction::toggled, this, [this, tool = spec.tool](bool checked) {
            if (checked)
                setTool(tool);
            else if (m_tool == tool && std::ranges::none_of(m_actionGroup->actions(), &QAction::isChecked))
                setTool(std::nullopt);
        });
        m_actions[spec.tool] = action;
    }
}

void ToolState::setTool(std::optional<Tool> tool)
{
    if (tool == m_tool)
        return;
    const auto previous = std::exchange(m_tool, tool);
    if (tool)
        action(*tool)->setChecked(true);
    else
        action(*previous)->setChecked(false);
    emit toolChanged();
}

void ToolState::setEnabled(bool enabled)
{
    m_actionGroup->setEnabled(enabled);
}

QList<QList<QAction *>> ToolState::toolbarItems() const
{
    QList<QList<QAction *>> items;
    for (const QList<Tool> &group : toolGroups()) {
        QList<QAction *> &item = items.emplaceBack();
        for (const Tool tool : group)
            item.append(action(tool));
    }
    return items;
}

QList<QAction *> ToolState::actions() const
{
    return m_actionGroup->actions();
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

int ToolState::minWidth() const
{
    return minWidthOf(*m_tool);
}

int ToolState::maxWidth() const
{
    return maxWidthOf(*m_tool);
}

void ToolState::setWidth(int width)
{
    if (!variant().hasWidth && !isBrush())
        return;
    annotation::Style style = this->style();
    style.width = std::clamp(width, minWidth(), maxWidth());
    setStyle(style);
}

void ToolState::setFontFamily(const QString &family)
{
    annotation::Style style = this->style();
    style.fontFamily = family;
    setStyle(style);
}

void ToolState::setOutlineWidth(int width)
{
    annotation::Style style = this->style();
    style.variant = annotation::TextAnnotation::WithOutline;
    style.outlineWidth = width;
    setStyle(style);
}

void ToolState::setOutlineColor(const QColor &color)
{
    annotation::Style style = this->style();
    style.variant = annotation::TextAnnotation::WithOutline;
    style.outlineColor = color;
    setStyle(style);
}

void ToolState::setNumbering(int numbering)
{
    annotation::Style style = this->style();
    style.numbering = numbering;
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
    if (isBrush() && !canBrush())
        setBrush(false);
}

bool ToolState::canBrush() const
{
    return m_tool == Tool::Mosaic && style().variant != annotation::MosaicTextures::Barcode;
}

bool ToolState::hasCornerRadius() const
{
    return toolSpec(*m_tool).hasCornerRadius
        && (m_tool != Tool::Mosaic || style().variant != annotation::MosaicTextures::Barcode);
}

bool ToolState::hasColor() const
{
    return toolSpec(*m_tool).hasColor
        || (m_tool == Tool::Mosaic && style().variant == annotation::MosaicTextures::Noise);
}

bool ToolState::hasBlockSize() const
{
    return m_tool == Tool::Mosaic && style().variant == annotation::MosaicTextures::Pixels;
}

void ToolState::setBrush(bool brush)
{
    if (m_brush == brush)
        return;
    m_brush = brush;
    kBrush.save(toolSpec(Tool::Mosaic).settingsKey, brush);
    emit brushChanged();
}

void ToolState::setBlockSize(int size)
{
    annotation::Style style = this->style();
    style.blockSize = std::clamp(size, annotation::kMinBlockSize, annotation::kMaxBlockSize);
    setStyle(style);
}

void ToolState::setDimming(int dimming)
{
    m_dimming = clampDimming(dimming);
    kDimming.save(toolSpec(Tool::Spotlight).settingsKey, m_dimming);
    emit dimmingChanged();
}

void ToolState::setNextNumber(int number)
{
    if (number == m_nextNumber)
        return;
    m_nextNumber = number;
    emit nextNumberChanged();
}

} // namespace stasis
