#include "capture/PropertyBar.h"

#include "annotation/Style.h"
#include "capture/ToolState.h"
#include "ui/ColorControl.h"
#include "ui/NumberField.h"
#include "ui/Panel.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>

#include <algorithm>
#include <memory>

namespace stasis {

namespace {

constexpr int kSliderLength = 96;

// 菜单的上下内边距，也是样式按钮到左边的距离。
constexpr int kPadding = 4;
// 菜单左右两边到滑杆、数值和色块看得见的部分的距离。
constexpr int kSidePadding = 12;
// 色块四周自带的空白。
constexpr int kSwatchPadding = 4;

// 滑杆。用鼠标很难调准，点过或拖过以后可以用方向键每次加减 1。
class Slider : public QSlider {
public:
    Slider(int minimum, int maximum, const QString &toolTip, QWidget *parent)
        : QSlider(Qt::Horizontal, parent)
    {
        setRange(minimum, maximum);
        setFixedWidth(kSliderLength);
        setFocusPolicy(Qt::ClickFocus);
        setToolTip(toolTip);
    }

protected:
    // 收起以后，方向键回到截图窗口。
    void hideEvent(QHideEvent *event) override
    {
        QSlider::hideEvent(event);
        clearFocus();
    }
};

// 滑块右边的数值，宽度按最大值留出。
QLabel *createValueLabel(int maximum, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    label->setFixedWidth(label->fontMetrics().horizontalAdvance(QString::number(maximum)));
    return label;
}

} // namespace

PropertyBar::PropertyBar(ToolState *tools, const QColorTransform &toDisplay, QWidget *parent)
    : QWidget(parent)
    , m_tools(tools)
    , m_variantLayout(new QHBoxLayout)
    , m_variantButtons(new QButtonGroup(this))
    , m_variantSeparator(ui::createPanelSeparator(this))
    , m_modes(new QWidget(this))
    , m_modeButtons(new QButtonGroup(this))
    , m_brushLabel(new QLabel(tr("笔宽"), this))
    , m_width(new Slider(annotation::kMinWidth, annotation::kMaxWidth,
                         tr("粗细。可以用滚轮或触摸板双指上下滑动调整，再按方向键微调"), this))
    , m_widthLabel(createValueLabel(annotation::kMaxWidth, this))
    , m_cornerRadiusGroup(new QWidget(this))
    , m_cornerRadius(new ui::NumberField(annotation::kMaxCornerRadius, m_cornerRadiusGroup))
    , m_colorSeparator(ui::createPanelSeparator(this))
    , m_color(new ui::ColorControl(toDisplay, this))
    , m_blockGroup(new QWidget(this))
    , m_blockSize(new Slider(annotation::kMinBlockSize, annotation::kMaxBlockSize,
                             tr("像素块的边长。仍可能推断出内容，敏感信息请用噪点色块完整遮盖"), m_blockGroup))
    , m_blockLabel(createValueLabel(annotation::kMaxBlockSize, m_blockGroup))
    , m_dimmingGroup(new QWidget(this))
    , m_dimming(new Slider(
          0, annotation::kMaxDimming,
          tr("四周遮罩的深浅，0 是没有遮罩，100 是全黑。也可以用滚轮或触摸板双指上下滑动调整，再按方向键微调"),
          m_dimmingGroup))
    , m_dimmingLabel(createValueLabel(annotation::kMaxDimming, m_dimmingGroup))
{
    ui::applyPanelStyle(this);
    setCursor(Qt::ArrowCursor);

    m_variantLayout->setSpacing(2);

    auto *modes = new QHBoxLayout(m_modes);
    modes->setContentsMargins(0, 0, 0, 0);
    modes->setSpacing(2);
    const auto addMode = [&](int id, const QString &name, const QString &icon, const QString &tip) {
        auto *button = ui::createPanelButton(m_modes);
        button->setObjectName(name);
        button->setIcon(QIcon(icon));
        button->setToolTip(tip);
        button->setCheckable(true);
        m_modeButtons->addButton(button, id);
        modes->addWidget(button);
    };
    addMode(0, QStringLiteral("rectangle"), QStringLiteral(":/icons/rectangle-filled.svg"), tr("矩形绘制"));
    addMode(1, QStringLiteral("brush"), QStringLiteral(":/icons/brush.svg"),
            tr("画笔涂抹，滚轮调整笔宽，画完后不能编辑或删除"));

    m_blockSize->setObjectName(QStringLiteral("blockSize"));
    auto *blocks = new QHBoxLayout(m_blockGroup);
    blocks->setContentsMargins(0, 0, kSwatchPadding, 0);
    blocks->setSpacing(4);
    blocks->addWidget(ui::createPanelSeparator(m_blockGroup));
    blocks->addWidget(new QLabel(tr("块大小"), m_blockGroup));
    blocks->addWidget(m_blockSize);
    blocks->addWidget(m_blockLabel);

    auto *radiusLabel = new QLabel(tr("圆角"), m_cornerRadiusGroup);
    m_cornerRadius->setToolTip(tr("圆角的半径。选中矩形后，也可以拖动四角内侧的圆点调整"));
    auto *radiusLayout = new QHBoxLayout(m_cornerRadiusGroup);
    radiusLayout->setContentsMargins(0, 0, 0, 0);
    radiusLayout->setSpacing(4);
    radiusLayout->addWidget(ui::createPanelSeparator(m_cornerRadiusGroup));
    radiusLayout->addWidget(radiusLabel);
    radiusLayout->addWidget(m_cornerRadius);

    auto *dimmingLayout = new QHBoxLayout(m_dimmingGroup);
    // 数值靠着菜单的右边，没有色块那样自带的空白，在这里补上。
    dimmingLayout->setContentsMargins(0, 0, kSwatchPadding, 0);
    dimmingLayout->setSpacing(4);
    dimmingLayout->addWidget(new QLabel(tr("遮罩"), m_dimmingGroup));
    dimmingLayout->addWidget(m_dimming);
    dimmingLayout->addWidget(m_dimmingLabel);

    auto *layout = new QHBoxLayout(this);
    layout->setSpacing(4);
    layout->addLayout(m_variantLayout);
    layout->addWidget(m_variantSeparator);
    layout->addWidget(m_modes);
    layout->addWidget(m_brushLabel);
    layout->addWidget(m_width);
    layout->addWidget(m_widthLabel);
    layout->addWidget(m_cornerRadiusGroup);
    layout->addWidget(m_blockGroup);
    layout->addWidget(m_colorSeparator);
    layout->addWidget(m_color);
    layout->addWidget(m_dimmingGroup);
    // 荧光笔没有样式按钮，也留出按钮的高度，各种工具的菜单才一样高。
    const std::unique_ptr<QToolButton> button(ui::createPanelButton(this));
    layout->addStrut(button->sizeHint().height());

    connect(m_variantButtons, &QButtonGroup::idClicked, m_tools, &ToolState::setVariant);
    connect(m_modeButtons, &QButtonGroup::idClicked, this, [this](int id) { m_tools->setBrush(id == 1); });
    connect(m_tools, &ToolState::brushChanged, this, &PropertyBar::syncWithStyle);
    connect(m_blockSize, &QSlider::valueChanged, m_tools, &ToolState::setBlockSize);
    connect(m_width, &QSlider::valueChanged, m_tools, &ToolState::setWidth);
    connect(m_cornerRadius, &ui::NumberField::valueEdited, m_tools, &ToolState::setCornerRadius);
    connect(m_color, &ui::ColorControl::colorChanged, m_tools, &ToolState::setColor);
    connect(m_dimming, &QSlider::valueChanged, m_tools, &ToolState::setDimming);
    connect(m_tools, &ToolState::toolChanged, this, &PropertyBar::rebuildVariants);
    connect(m_tools, &ToolState::styleChanged, this, &PropertyBar::syncWithStyle);
    connect(m_tools, &ToolState::dimmingChanged, this, &PropertyBar::syncWithDimming);
    syncWithDimming();
}

void PropertyBar::rebuildVariants()
{
    const auto tool = m_tools->tool();
    if (!tool)
        return;

    // 每种工具的样式选项不同，换工具时重建样式按钮。
    qDeleteAll(m_variantButtons->buttons());
    const ToolSpec &spec = toolSpec(*tool);
    const QList<ToolVariant> &variants = spec.variants;
    const bool hasChoice = variants.size() > 1;
    for (qsizetype i = 0; i < variants.size(); ++i) {
        QToolButton *button = ui::createPanelButton(this);
        button->setIcon(QIcon(variants[i].icon));
        button->setToolTip(variants[i].name);
        button->setCheckable(true);
        m_variantButtons->addButton(button, int(i));
        m_variantLayout->addWidget(button);
        // 菜单正显示时，新加的按钮默认要等到事件循环才显示，下面算尺寸时会漏掉它们。
        button->setVisible(hasChoice);
    }
    m_variantSeparator->setVisible(hasChoice);
    // 没有样式按钮时，最左边是滑杆。
    layout()->setContentsMargins(hasChoice ? kPadding : kSidePadding, kPadding, kSidePadding - kSwatchPadding,
                                 kPadding);
    m_modes->setVisible(tool == Tool::Mosaic);
    m_dimmingGroup->setVisible(tool == Tool::Spotlight);
    m_color->setPresets(QList<QColor>{spec.defaultStyle.color} + spec.presetColors);
    syncWithStyle();
    adjustSize();
}

// 只在选中了工具时调用。
void PropertyBar::syncWithStyle()
{
    const annotation::Style &style = m_tools->style();
    m_variantButtons->button(style.variant)->setChecked(true);
    const ToolSpec &spec = toolSpec(*m_tools->tool());
    const bool brush = m_tools->isBrush();
    m_modeButtons->button(brush ? 1 : 0)->setChecked(true);
    m_brushLabel->setVisible(brush);
    const bool hasWidth = brush || std::ranges::any_of(spec.variants, &ToolVariant::hasWidth);
    m_width->setVisible(hasWidth);
    m_widthLabel->setVisible(hasWidth);
    m_cornerRadiusGroup->setVisible(spec.hasCornerRadius && !brush);
    m_colorSeparator->setVisible(m_tools->hasColor());
    m_color->setVisible(m_tools->hasColor());
    m_blockGroup->setVisible(m_tools->hasBlockSize());
    const QSignalBlocker blockSignals(m_blockSize);
    m_blockSize->setValue(style.blockSize);
    m_blockLabel->setNum(style.blockSize);
    const QSignalBlocker blocker(m_width);
    m_width->setMaximum(brush ? annotation::kMaxBrushWidth : annotation::kMaxWidth);
    m_width->setValue(style.width);
    m_widthLabel->setNum(style.width);
    m_width->setEnabled(brush || m_tools->variant().hasWidth);
    m_widthLabel->setEnabled(brush || m_tools->variant().hasWidth);
    m_cornerRadius->setValue(style.cornerRadius);
    m_color->setColor(style.color);
    if (spec.tool == Tool::Mosaic)
        adjustSize();
}

void PropertyBar::focusSlider()
{
    if (m_tools->tool() == Tool::Spotlight)
        m_dimming->setFocus();
    else if (m_tools->hasBlockSize() && !m_tools->isBrush())
        m_blockSize->setFocus();
    else if (m_width->isVisible())
        m_width->setFocus();
}

void PropertyBar::syncWithDimming()
{
    const QSignalBlocker blocker(m_dimming);
    m_dimming->setValue(m_tools->dimming());
    m_dimmingLabel->setNum(m_tools->dimming());
}

} // namespace stasis
