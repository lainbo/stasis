#include "capture/PropertyBar.h"

#include "annotation/Style.h"
#include "capture/ToolState.h"
#include "ui/ColorControl.h"
#include "ui/Panel.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>

namespace stasis {

namespace {

constexpr int kWidthSliderLength = 96;

} // namespace

PropertyBar::PropertyBar(ToolState *tools, const QColorTransform &toDisplay, QWidget *parent)
    : QWidget(parent)
    , m_tools(tools)
    , m_variantLayout(new QHBoxLayout)
    , m_variantButtons(new QButtonGroup(this))
    , m_variantSeparator(ui::createPanelSeparator(this))
    , m_width(new QSlider(Qt::Horizontal, this))
    , m_widthLabel(new QLabel(this))
    , m_color(new ui::ColorControl(toDisplay, this))
{
    ui::applyPanelStyle(this);
    setCursor(Qt::ArrowCursor);

    m_variantLayout->setSpacing(2);

    m_width->setRange(annotation::kMinWidth, annotation::kMaxWidth);
    m_width->setFixedWidth(kWidthSliderLength);
    m_width->setFocusPolicy(Qt::NoFocus);
    m_width->setToolTip(tr("粗细。画完后也可以用滚轮或触摸板双指上下滑动调整"));
    m_widthLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_widthLabel->setFixedWidth(m_widthLabel->fontMetrics().horizontalAdvance(QString::number(annotation::kMaxWidth)));

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 4, 8, 4);
    layout->setSpacing(4);
    layout->addLayout(m_variantLayout);
    layout->addWidget(m_variantSeparator);
    layout->addWidget(m_width);
    layout->addWidget(m_widthLabel);
    layout->addWidget(ui::createPanelSeparator(this));
    layout->addWidget(m_color);

    connect(m_variantButtons, &QButtonGroup::idClicked, m_tools, &ToolState::setVariant);
    connect(m_width, &QSlider::valueChanged, m_tools, &ToolState::setWidth);
    connect(m_color, &ui::ColorControl::colorChanged, m_tools, &ToolState::setColor);
    connect(m_tools, &ToolState::toolChanged, this, &PropertyBar::rebuildVariants);
    connect(m_tools, &ToolState::styleChanged, this, &PropertyBar::syncWithStyle);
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
    m_color->setDefaultColor(spec.defaultStyle.color);
    syncWithStyle();
    adjustSize();
}

// 只在选中了工具时调用。
void PropertyBar::syncWithStyle()
{
    const annotation::Style &style = m_tools->style();
    m_variantButtons->button(style.variant)->setChecked(true);
    const QSignalBlocker blocker(m_width);
    m_width->setValue(style.width);
    m_widthLabel->setNum(style.width);
    m_color->setColor(style.color);
}

} // namespace stasis
