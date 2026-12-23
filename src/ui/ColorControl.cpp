#include "ui/ColorControl.h"

#include "ui/ColorPicker.h"
#include "ui/ColorSwatch.h"
#include "ui/RecentColors.h"

#include <QHBoxLayout>

namespace stasis::ui {

ColorControl::ColorControl(const QColorTransform &toDisplay, QWidget *parent)
    : QWidget(parent)
    , m_toDisplay(toDisplay)
    , m_layout(new QHBoxLayout(this))
    , m_picker(new ColorPicker(toDisplay, this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(2);

    m_custom = new ColorSwatch(toDisplay, QColor(), true, this);
    m_custom->setToolTip(tr("自定义颜色"));
    connect(m_custom, &QAbstractButton::clicked, this, [this] {
        // 正在用的可能还没有列出，例如上次截图留下的。先记下来，换成别的以后还能找回来。
        rememberCustomColor();
        m_picker->popup(m_color, QRect(m_custom->mapToGlobal(QPoint(0, 0)), m_custom->size()));
    });
    m_layout->addWidget(m_custom);

    connect(m_picker, &ColorPicker::colorPicked, this, &ColorControl::choose);
    // 在渐变里拖动时会经过很多颜色，关闭时才是最后选定的。
    connect(m_picker, &ColorPicker::closed, this, &ColorControl::rememberCustomColor);
}

void ColorControl::setPresets(const QList<QColor> &colors)
{
    qDeleteAll(m_presets);
    m_presets.clear();
    for (const QColor &color : colors) {
        auto *swatch = new ColorSwatch(m_toDisplay, color, false, this);
        swatch->setToolTip(color.name());
        connect(swatch, &QAbstractButton::clicked, this, [this, color] { choose(color); });
        m_layout->insertWidget(int(m_presets.size()), swatch);
        // 控件正显示时，新加的色块默认要等到事件循环才显示，外面的菜单算尺寸时会漏掉它们。
        swatch->show();
        m_presets.append(swatch);
    }
    // 立即更新布局，外面的菜单接着算尺寸时才是新的宽度。
    m_layout->activate();
}

void ColorControl::setColor(const QColor &color)
{
    m_color = color;
    bool listed = false;
    for (ColorSwatch *preset : m_presets) {
        const bool selected = preset->color() == color;
        preset->setSelected(selected);
        listed |= selected;
    }
    m_custom->setSelected(!listed);
    m_custom->setColor(listed ? QColor() : color);
}

void ColorControl::choose(const QColor &color)
{
    if (color == m_color)
        return;
    setColor(color);
    emit colorChanged(color);
}

void ColorControl::rememberCustomColor()
{
    if (const QColor color = m_custom->color(); color.isValid())
        addRecentColor(color);
}

} // namespace stasis::ui
