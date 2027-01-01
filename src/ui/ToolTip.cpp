#include "ui/ToolTip.h"

#include "platform/Windowing.h"
#include "ui/Motion.h"
#include "ui/Panel.h"
#include "ui/PanelShadow.h"

#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>

namespace stasis::ui {

using namespace std::chrono_literals;

namespace {

// 文字超过这个宽度时换行。
constexpr int kMaxTextWidth = 280;
// 提示和面板的间距。
constexpr int kGap = 6;
// 鼠标一直停着时，显示这么久以后收起。
constexpr auto kShownTime = 10s;
// 鼠标离开后过一会儿才收起。移到旁边的按钮上时，提示直接换成新的，中间不闪。
constexpr auto kLeaveDelay = 100ms;

QLabel *createLabel(int fontSize, QWidget *parent)
{
    auto *label = new QLabel(parent);
    // 文件夹的名字里可能有 < 和 >。
    label->setTextFormat(Qt::PlainText);
    QFont font = label->font();
    font.setPixelSize(fontSize);
    label->setFont(font);
    return label;
}

// 显示 text，太长时换行，大小正好放下它。
void setWrappedText(QLabel *label, const QString &text)
{
    label->setText(text);
    label->setVisible(!text.isEmpty());
    // QLabel 自己算的宽度会让每行长短不一。
    const QRect area(0, 0, kMaxTextWidth, QWIDGETSIZE_MAX);
    label->setFixedSize(label->fontMetrics().boundingRect(area, Qt::TextWordWrap, text).size());
}

} // namespace

ToolTip::ToolTip()
    : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput)
{
    setObjectName(QStringLiteral("toolTip"));
    // 半透明的顶层窗口不画样式表背景，外观放在里面的面板上。
    setAttribute(Qt::WA_TranslucentBackground);
    auto *panel = new QWidget(this);
    applyPanelStyle(panel);
    auto *windowLayout = new QVBoxLayout(this);
    windowLayout->setContentsMargins(0, 0, 0, 0);
    // 窗口始终正好放下内容。
    windowLayout->setSizeConstraint(QLayout::SetFixedSize);
    windowLayout->addWidget(panel);
    addPopupShadow(this, panel);

    m_name = createLabel(13, panel);
    m_name->setWordWrap(true);
    m_shortcut = createLabel(11, panel);
    m_shortcut->setObjectName(QStringLiteral("shortcut"));
    // 样式表默认到第一次显示时才生效，那之前算大小会漏掉内边距。
    m_shortcut->ensurePolished();
    m_detail = createLabel(12, panel);
    m_detail->setObjectName(QStringLiteral("detail"));
    m_detail->setWordWrap(true);

    auto *heading = new QHBoxLayout;
    heading->setSpacing(8);
    heading->addWidget(m_name);
    heading->addWidget(m_shortcut);
    heading->addStretch();
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(3);
    layout->addLayout(heading);
    layout->addWidget(m_detail);

    m_hideTimer.setSingleShot(true);
    connect(&m_hideTimer, &QTimer::timeout, this,
            [this] { fadeWindowOut(this, kFadeOutDuration, [this] { hide(); }); });
    qApp->installEventFilter(this);
}

bool ToolTip::eventFilter(QObject *object, QEvent *event)
{
    const auto hideNow = [this] {
        m_hideTimer.stop();
        stopWindowFade(this);
        hide();
    };
    switch (event->type()) {
    case QEvent::ToolTip:
        if (const auto *widget = qobject_cast<QWidget *>(object); widget && !widget->toolTip().isEmpty()) {
            showFor(widget);
            return true;
        }
        break;
    case QEvent::Leave:
        if (object == m_widget)
            m_hideTimer.start(kLeaveDelay);
        break;
    case QEvent::Hide:
        if (object == m_widget)
            hideNow();
        break;
    case QEvent::MouseButtonPress:
    // 按下快捷键时没有 KeyPress。
    case QEvent::ShortcutOverride:
    case QEvent::Wheel:
    case QEvent::WindowDeactivate:
        hideNow();
        break;
    default:
        break;
    }
    return false;
}

void ToolTip::showFor(const QWidget *widget)
{
    m_widget = widget;
    const QString heading = widget->toolTip().section(u'\n', 0, 0);
    const QString shortcut = heading.section(u'\t', 1);
    setWrappedText(m_name, heading.section(u'\t', 0, 0));
    m_shortcut->setText(shortcut);
    m_shortcut->setVisible(!shortcut.isEmpty());
    setWrappedText(m_detail, widget->toolTip().section(u'\n', 1));
    // 默认要等到事件循环才重新布局，下面算位置时要用新的大小。先算面板的，再算窗口的。
    m_name->parentWidget()->layout()->activate();
    layout()->activate();

    move(positionFor(widget));
    platform::preparePopupWindow(this);
    fadeWindowIn(this, 120);
    m_hideTimer.start(kShownTime);
}

QPoint ToolTip::positionFor(const QWidget *widget) const
{
    const QRect screen = widget->screen()->geometry();
    const QWidget *panel = enclosingPanel(widget);
    const int panelTop = panel->mapToGlobal(QPoint()).y();
    const int center = widget->mapToGlobal(widget->rect().center()).x();
    const int x = std::max(screen.x(), std::min(center - width() / 2, screen.x() + screen.width() - width()));
    const int below = panelTop + panel->height() + kGap;
    const int above = panelTop - kGap - height();
    const QRect area(QPoint(x, below), size());
    const bool isBlocked = area.bottom() > screen.bottom() || coversPanel(area, widget->window());
    return {x, isBlocked && above >= screen.y() ? above : below};
}

} // namespace stasis::ui
