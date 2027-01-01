#include "capture/PropertyBar.h"

#include "annotation/NumberAnnotation.h"
#include "annotation/Style.h"
#include "capture/ToolState.h"
#include "platform/Windowing.h"
#include "ui/ColorControl.h"
#include "ui/Colors.h"
#include "ui/FontBox.h"
#include "ui/Icon.h"
#include "ui/Motion.h"
#include "ui/NumberField.h"
#include "ui/Panel.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCursor>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>

#include <algorithm>
#include <memory>

namespace stasis {

namespace {

constexpr int kSliderLength = 96;

// 菜单左右两边到滑杆、数值和色块看得见的部分的距离。
constexpr int kSidePadding = 12;
// 色块四周自带的空白。
constexpr int kSwatchPadding = 4;

// 三级菜单和二级菜单的间距。
constexpr int kOutlineMenuGap = 4;
// 鼠标离开三级菜单多少毫秒后收起，够从图标穿过空隙移到菜单上。
constexpr int kOutlineMenuDelay = 300;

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

// 用前三个数字表示 numbering，比如 1.2.3。
QString numberingName(annotation::Numbering numbering)
{
    QStringList numbers;
    for (int number = 1; number <= 3; ++number)
        numbers.append(annotation::numberText(number, numbering));
    return numbers.join(u'.');
}

} // namespace

// 调描边粗细和颜色的三级菜单。它是二级菜单的兄弟控件，这样才能显示在二级菜单外面。
class PropertyBar::OutlineMenu : public QWidget {
public:
    OutlineMenu(ToolState *tools, const QColorTransform &toDisplay, QWidget *parent)
        : QWidget(parent)
        , m_width(new Slider(annotation::kMinOutlineWidth, annotation::kMaxOutlineWidth,
                             PropertyBar::tr("options.outline.width"), this))
        , m_widthLabel(createValueLabel(annotation::kMaxOutlineWidth, this))
        , m_color(new ui::ColorControl(toDisplay, this))
    {
        setObjectName(QStringLiteral("outlineMenu"));
        ui::applyPanelStyle(this);
        setCursor(Qt::ArrowCursor);
        m_color->setPresets(QList<QColor>{Qt::white, Qt::black, ui::kRed} + ui::kPresetColors);

        auto *layout = new QHBoxLayout(this);
        const int padding = ui::panelShape().padding;
        layout->setContentsMargins(kSidePadding, padding, kSidePadding - kSwatchPadding, padding);
        layout->setSpacing(4);
        layout->addWidget(new QLabel(PropertyBar::tr("options.outline"), this));
        layout->addWidget(m_width);
        layout->addWidget(m_widthLabel);
        layout->addWidget(ui::createPanelSeparator(this));
        layout->addWidget(m_color);
        hide();

        connect(m_width, &QSlider::valueChanged, tools, &ToolState::setOutlineWidth);
        connect(m_color, &ui::ColorControl::colorChanged, tools, &ToolState::setOutlineColor);
        m_closeTimer.setSingleShot(true);
        m_closeTimer.setInterval(kOutlineMenuDelay);
        connect(&m_closeTimer, &QTimer::timeout, this, [this] {
            // 拖滑杆时鼠标可以在菜单外面，选自定义颜色时鼠标在选色面板上，都不算离开。
            if (isHovered(this) || isHovered(m_button) || QApplication::mouseButtons() != Qt::NoButton
                || QApplication::activePopupWidget())
                m_closeTimer.start();
            else
                closeAnimated();
        });
    }

    void setStyle(const annotation::Style &style)
    {
        const QSignalBlocker blocker(m_width);
        m_width->setValue(style.outlineWidth);
        m_widthLabel->setNum(style.outlineWidth);
        m_color->setColor(style.outlineColor);
    }

    // button 是 bar 里的描边按钮。在 bar 下面展开并和它左边对齐，下面放不下时展开到上面。
    void open(const QWidget *button, const QWidget *bar)
    {
        m_button = button;
        if (isVisible())
            return;
        adjustSize();
        int y = bar->y() + bar->height() + kOutlineMenuGap;
        if (y + height() > parentWidget()->height())
            y = bar->y() - kOutlineMenuGap - height();
        move(bar->x(), y);
        show();
        ui::slidePanel(parentWidget(), ui::PanelLayer::Tertiary, {}, this);
    }

    // 向左淡出收起；随后若马上打开其他三级菜单（如字体列表），会自动衔接成两段式切换。
    void closeAnimated()
    {
        if (isVisible())
            ui::slidePanelOut(this, ui::PanelLayer::Tertiary);
    }

    // 鼠标离开了按钮或菜单，过一会儿再看要不要收起。已经收起时不看，按钮可能马上要删掉。
    void closeLater()
    {
        if (isVisible())
            m_closeTimer.start();
    }
    QWidget *slider() const { return m_width; }

protected:
    void leaveEvent(QEvent *) override { closeLater(); }
    void hideEvent(QHideEvent *) override { m_closeTimer.stop(); }
    // 不传给截图窗口，否则会改字号。
    void wheelEvent(QWheelEvent *event) override { event->accept(); }

private:
    static bool isHovered(const QWidget *widget)
    {
        return widget->rect().contains(widget->mapFromGlobal(QCursor::pos()));
    }

    Slider *m_width = nullptr;
    QLabel *m_widthLabel = nullptr;
    ui::ColorControl *m_color = nullptr;
    const QWidget *m_button = nullptr;
    QTimer m_closeTimer;
};

PropertyBar::PropertyBar(ToolState *tools, const QColorTransform &toDisplay, QWidget *parent)
    : QWidget(parent)
    , m_tools(tools)
    , m_variantLayout(new QHBoxLayout)
    , m_variantButtons(new QButtonGroup(this))
    , m_variantSeparator(ui::createPanelSeparator(this))
    , m_modes(new QWidget(this))
    , m_modeButtons(new QButtonGroup(this))
    , m_smartMosaic(ui::createPanelButton(m_modes))
    , m_smartMosaicStatus(new QLabel(m_modes))
    , m_font(new ui::FontBox(this))
    , m_numberGroup(new QWidget(this))
    , m_numbering(ui::createPanelButton(m_numberGroup))
    , m_nextNumber(new ui::NumberField(annotation::kMaxStartNumber, m_numberGroup))
    , m_outline(new OutlineMenu(tools, toDisplay, parent))
    , m_widthName(new QLabel(this))
    , m_width(new Slider(annotation::kMinWidth, annotation::kMaxWidth, {}, this))
    , m_widthLabel(createValueLabel(annotation::kMaxWidth, this))
    , m_cornerRadiusGroup(new QWidget(this))
    , m_cornerRadius(new ui::NumberField(annotation::kMaxCornerRadius, m_cornerRadiusGroup))
    , m_colorSeparator(ui::createPanelSeparator(this))
    , m_color(new ui::ColorControl(toDisplay, this))
    , m_blockGroup(new QWidget(this))
    , m_blockSize(new Slider(annotation::kMinBlockSize, annotation::kMaxBlockSize, tr("options.mosaic.blockSize.hint"),
                             m_blockGroup))
    , m_blockLabel(createValueLabel(annotation::kMaxBlockSize, m_blockGroup))
    , m_dimmingGroup(new QWidget(this))
    , m_dimming(new Slider(0, annotation::kMaxDimming, tr("options.dimming.hint"), m_dimmingGroup))
    , m_dimmingLabel(createValueLabel(annotation::kMaxDimming, m_dimmingGroup))
{
    ui::applyPanelStyle(this);
    ui::markOptionsPanel(this);
    setCursor(Qt::ArrowCursor);

    m_variantLayout->setSpacing(2);

    auto *modes = new QHBoxLayout(m_modes);
    modes->setContentsMargins(0, 0, 0, 0);
    modes->setSpacing(2);
    const auto addMode = [&](int id, const QString &name, const QString &icon, const QString &tip) {
        auto *button = ui::createPanelButton(m_modes);
        button->setObjectName(name);
        button->setIcon(ui::createIcon(icon));
        button->setToolTip(tip);
        button->setCheckable(true);
        m_modeButtons->addButton(button, id);
        modes->addWidget(button);
    };
    addMode(0, QStringLiteral("rectangle"), QStringLiteral(":/icons/rectangle-filled.svg"),
            tr("options.mosaic.rectangle"));
    addMode(1, QStringLiteral("brush"), QStringLiteral(":/icons/brush.svg"), tr("options.mosaic.brush"));
    m_smartMosaic->setObjectName(QStringLiteral("smartMosaic"));
    m_smartMosaic->setIcon(ui::createIcon(QStringLiteral(":/icons/smart-mosaic.svg")));
    m_smartMosaic->setToolTip(tr("options.mosaic.smart"));
    m_smartMosaicStatus->setObjectName(QStringLiteral("smartMosaicStatus"));
    modes->addWidget(m_smartMosaic);
    modes->addWidget(m_smartMosaicStatus);

    m_font->setToolTip(tr("options.font"));
    createNumberGroup();

    m_blockSize->setObjectName(QStringLiteral("blockSize"));
    auto *blocks = new QHBoxLayout(m_blockGroup);
    blocks->setContentsMargins(0, 0, kSwatchPadding, 0);
    blocks->setSpacing(4);
    blocks->addWidget(ui::createPanelSeparator(m_blockGroup));
    blocks->addWidget(new QLabel(tr("options.mosaic.blockSize"), m_blockGroup));
    blocks->addWidget(m_blockSize);
    blocks->addWidget(m_blockLabel);

    auto *radiusLabel = new QLabel(tr("options.cornerRadius"), m_cornerRadiusGroup);
    m_cornerRadius->setObjectName(QStringLiteral("cornerRadius"));
    m_cornerRadius->setToolTip(tr("options.cornerRadius.hint"));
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
    dimmingLayout->addWidget(new QLabel(tr("options.dimming"), m_dimmingGroup));
    dimmingLayout->addWidget(m_dimming);
    dimmingLayout->addWidget(m_dimmingLabel);

    auto *layout = new QHBoxLayout(this);
    layout->setSpacing(4);
    layout->addLayout(m_variantLayout);
    layout->addWidget(m_variantSeparator);
    layout->addWidget(m_modes);
    layout->addWidget(m_font);
    layout->addWidget(m_numberGroup);
    layout->addWidget(m_widthName);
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

    // 旁白切换按钮时没有 idClicked()。
    connect(m_variantButtons, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (on)
            m_tools->setVariant(id);
    });
    connect(m_modeButtons, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (on)
            m_tools->setBrush(id == 1);
    });
    connect(m_tools, &ToolState::brushChanged, this, &PropertyBar::syncWithStyle);
    connect(m_smartMosaic, &QToolButton::clicked, this, &PropertyBar::smartMosaicRequested);
    connect(m_blockSize, &QSlider::valueChanged, m_tools, &ToolState::setBlockSize);
    connect(m_width, &QSlider::valueChanged, m_tools, &ToolState::setWidth);
    connect(m_font, &ui::FontBox::opened, m_outline, &OutlineMenu::closeAnimated);
    connect(m_font, &ui::FontBox::familyChosen, m_tools, &ToolState::setFontFamily);
    connect(m_nextNumber, &ui::NumberField::valueEdited, m_tools, &ToolState::setNextNumber);
    connect(m_tools, &ToolState::nextNumberChanged, this, [this] { m_nextNumber->setValue(m_tools->nextNumber()); });
    connect(m_cornerRadius, &ui::NumberField::valueEdited, m_tools, &ToolState::setCornerRadius);
    connect(m_color, &ui::ColorControl::colorChanged, m_tools, &ToolState::setColor);
    connect(m_dimming, &QSlider::valueChanged, m_tools, &ToolState::setDimming);
    connect(m_tools, &ToolState::toolChanged, this, &PropertyBar::rebuildVariants);
    connect(m_tools, &ToolState::styleChanged, this, &PropertyBar::syncWithStyle);
    connect(m_tools, &ToolState::dimmingChanged, this, &PropertyBar::syncWithDimming);
    syncWithDimming();
}

void PropertyBar::createNumberGroup()
{
    auto *menu = new QMenu(m_numbering);
    ui::applyPanelMenuStyle(menu);
    ui::placeMenuBelowPanel(menu);
    connect(menu, &QMenu::aboutToShow, menu, [menu] { platform::preparePopupWindow(menu); });
    m_numbering->setObjectName(QStringLiteral("numbering"));
    m_numbering->setToolTip(tr("options.numbering"));
    m_numbering->setMenu(menu);
    m_numbering->setPopupMode(QToolButton::InstantPopup);
    // 箭头在文字右边。
    m_numbering->setIcon(ui::createIcon(QStringLiteral(":/icons/chevron-down.svg")));
    m_numbering->setIconSize(QSize(12, 12));
    m_numbering->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_numbering->setLayoutDirection(Qt::RightToLeft);
    int width = 0;
    for (const annotation::Numbering numbering : annotation::kNumberings) {
        const QString name = numberingName(numbering);
        connect(menu->addAction(name), &QAction::triggered, m_tools,
                [this, numbering] { m_tools->setNumbering(int(numbering)); });
        m_numbering->setText(name);
        width = std::max(width, m_numbering->sizeHint().width());
    }
    // 按最宽的留出，换类型时菜单的宽度不变。
    m_numbering->setFixedWidth(width);

    m_nextNumber->setObjectName(QStringLiteral("nextNumber"));
    m_nextNumber->setToolTip(tr("options.nextNumber.hint"));
    m_nextNumber->setValue(m_tools->nextNumber());

    auto *layout = new QHBoxLayout(m_numberGroup);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(m_numbering);
    layout->addWidget(new QLabel(tr("options.nextNumber"), m_numberGroup));
    layout->addWidget(m_nextNumber);
    layout->addWidget(ui::createPanelSeparator(m_numberGroup));
}

void PropertyBar::rebuildVariants()
{
    const auto tool = m_tools->tool();
    if (!tool)
        return;

    if (isVisible())
        m_previousSnapshot = ui::captureSnapshot(this);
    m_outline->closeAnimated();
    // 每种工具的样式选项不同，换工具时重建样式按钮。
    qDeleteAll(m_variantButtons->buttons());
    const ToolSpec &spec = toolSpec(*tool);
    const QList<ToolVariant> &variants = spec.variants;
    const bool hasChoice = variants.size() > 1;
    for (qsizetype i = 0; i < variants.size(); ++i) {
        QToolButton *button = ui::createPanelButton(this);
        button->setIcon(ui::createIcon(variants[i].icon));
        // 三级菜单紧挨着按钮展开，文字提示会盖住它。
        if (variants[i].hasOutline)
            button->installEventFilter(this);
        else
            button->setToolTip(variants[i].name());
        button->setCheckable(true);
        m_variantButtons->addButton(button, int(i));
        m_variantLayout->addWidget(button);
        // 菜单正显示时，新加的按钮默认要等到事件循环才显示，下面算尺寸时会漏掉它们。
        button->setVisible(hasChoice);
    }
    m_variantSeparator->setVisible(hasChoice);
    // 样式按钮到菜单的左边和上下一样远。没有样式按钮时，最左边是滑杆。
    const int padding = ui::panelShape().padding;
    layout()->setContentsMargins(hasChoice ? padding : kSidePadding, padding, kSidePadding - kSwatchPadding, padding);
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
    // 别的工具没有画笔，这里只是跟着显示，不算用户切换。
    const QSignalBlocker modeBlocker(m_modeButtons);
    m_modeButtons->button(brush ? 1 : 0)->setChecked(true);
    m_modeButtons->button(1)->setEnabled(m_tools->canBrush());
    // 提示说的是点文字补上，用画笔时点一下是画一个点。
    m_smartMosaicStatus->setVisible(!brush && !m_smartMosaicStatus->text().isEmpty());
    const bool text = spec.tool == Tool::Text;
    m_font->setVisible(text);
    m_font->setFamily(style.fontFamily);
    const bool number = spec.tool == Tool::Number;
    m_numberGroup->setVisible(number);
    m_numbering->setText(numberingName(annotation::Numbering(style.numbering)));
    m_widthName->setVisible(brush || text || number);
    m_widthName->setText(brush ? tr("options.width") : tr("options.fontSize"));
    const bool hasWidth = brush || std::ranges::any_of(spec.variants, &ToolVariant::hasWidth);
    m_width->setVisible(hasWidth);
    m_widthLabel->setVisible(hasWidth);
    m_cornerRadiusGroup->setVisible(m_tools->hasCornerRadius() && !brush);
    m_colorSeparator->setVisible(m_tools->hasColor());
    m_color->setVisible(m_tools->hasColor());
    m_blockGroup->setVisible(m_tools->hasBlockSize());
    const QSignalBlocker blockSignals(m_blockSize);
    m_blockSize->setValue(style.blockSize);
    m_blockLabel->setNum(style.blockSize);
    const QSignalBlocker blocker(m_width);
    m_width->setToolTip(text || number ? tr("options.fontSize.hint") : tr("options.width.hint"));
    m_width->setRange(m_tools->minWidth(), m_tools->maxWidth());
    m_width->setValue(style.width);
    m_widthLabel->setNum(style.width);
    m_width->setEnabled(brush || m_tools->variant().hasWidth);
    m_widthLabel->setEnabled(brush || m_tools->variant().hasWidth);
    m_cornerRadius->setValue(style.cornerRadius);
    m_color->setColor(style.color);
    m_outline->setStyle(style);
    if (spec.tool == Tool::Mosaic) {
        // 里面的提示换了文字，要先算好它们占的大小。
        m_modes->updateGeometry();
        adjustSize();
    }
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

void PropertyBar::setEditor(QWidget *editor)
{
    m_width->setFocusProxy(editor);
    m_outline->slider()->setFocusProxy(editor);
}

void PropertyBar::setSmartMosaicEnabled(bool enabled)
{
    m_smartMosaic->setEnabled(enabled);
}

void PropertyBar::setSmartMosaicStatus(const QString &status)
{
    m_smartMosaicStatus->setText(status);
    if (m_tools->tool())
        syncWithStyle();
}

QString PropertyBar::smartMosaicStatus() const
{
    return m_smartMosaicStatus->text();
}

std::optional<ui::Snapshot> PropertyBar::takePreviousSnapshot()
{
    return std::exchange(m_previousSnapshot, std::nullopt);
}

// 只监听有描边的样式按钮。
bool PropertyBar::eventFilter(QObject *object, QEvent *event)
{
    // 正在选字体时不展开，免得盖住字体列表。
    if (event->type() == QEvent::Enter && !m_font->hasFocus())
        m_outline->open(qobject_cast<QWidget *>(object), this);
    else if (event->type() == QEvent::Leave)
        m_outline->closeLater();
    return QWidget::eventFilter(object, event);
}

void PropertyBar::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    m_outline->closeAnimated();
}

void PropertyBar::syncWithDimming()
{
    const QSignalBlocker blocker(m_dimming);
    m_dimming->setValue(m_tools->dimming());
    m_dimmingLabel->setNum(m_tools->dimming());
}

} // namespace stasis
