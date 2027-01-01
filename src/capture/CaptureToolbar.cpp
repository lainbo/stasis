#include "capture/CaptureToolbar.h"

#include "platform/Windowing.h"
#include "ui/Appearance.h"
#include "ui/Icon.h"
#include "ui/Panel.h"
#include "ui/ShortcutField.h"

#include <QAction>
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>

namespace stasis {

namespace {

// 把手的宽度。图标两边是空白，超出的部分不显示。
constexpr int kDragHandleWidth = 12;

// 工具栏最左边的把手。
class DragHandle : public QWidget {
public:
    explicit DragHandle(QWidget *parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("dragHandle"));
        setCursor(Qt::SizeAllCursor);
        setFixedWidth(kDragHandleWidth);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QRect icon(QPoint(), ui::kPanelIconSize);
        icon.moveCenter(rect().center());
        QPainter painter(this);
        ui::createIcon(QStringLiteral(":/icons/drag-handle.svg")).paint(&painter, icon);
    }
};

void addToolMenu(QToolButton *button, const QList<QAction *> &tools)
{
    auto *menu = new QMenu(button);
    ui::applyPanelMenuStyle(menu);
    ui::placeMenuBelowPanel(menu);
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu] { platform::preparePopupWindow(menu); });
    for (QAction *tool : tools) {
        // 从菜单里选的工具总是打开，不像点按钮那样切换开关。
        QObject::connect(menu->addAction(tool->icon(), tool->text()), &QAction::triggered, tool,
                         [tool] { tool->setChecked(true); });
        // 点选已有的标注也会换工具，按钮始终显示最近打开的那个。
        QObject::connect(tool, &QAction::toggled, button, [button, tool](bool checked) {
            if (checked)
                button->setDefaultAction(tool);
        });
    }
    button->setMenu(menu);
    button->setPopupMode(QToolButton::MenuButtonPopup);
}

} // namespace

CaptureToolbar::CaptureToolbar(const QList<QList<QAction *>> &items, QWidget *parent)
    : QWidget(parent)
{
    ui::applyPanelStyle(this);
    setCursor(Qt::ArrowCursor);

    const ui::PanelShape shape = ui::panelShape();
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(shape.padding, shape.padding, shape.padding, shape.padding);
    layout->setSpacing(shape.spacing);
    for (const QList<QAction *> &item : items) {
        if (item.isEmpty()) {
            layout->addWidget(ui::createPanelSeparator(this));
            continue;
        }
        QToolButton *button = ui::createPanelButton(this);
        // 文字按钮本身比图标按钮矮，撑到一样高，底色才能对齐。
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        button->setDefaultAction(item.first());
        const bool isPrimary = item.first()->property("primary").toBool() && ui::panelTheme() == ui::PanelTheme::Island;
        button->setProperty("stasisPrimary", isPrimary);
        if (item.first()->icon().isNull())
            button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        else if (isPrimary || item.first()->priority() == QAction::HighPriority)
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        if (item.size() > 1)
            addToolMenu(button, item);
        layout->addWidget(button);
    }
    adjustSize();
}

ToolbarDrag *CaptureToolbar::addDragHandle()
{
    static_cast<QBoxLayout *>(layout())->insertWidget(0, new DragHandle(this));
    adjustSize();
    return new ToolbarDrag(this, this);
}

ToolbarDrag::ToolbarDrag(QWidget *area, const CaptureToolbar *toolbar)
    : QObject(area)
    , m_area(area)
    , m_toolbar(toolbar)
{
    area->installEventFilter(this);
}

bool ToolbarDrag::eventFilter(QObject *, QEvent *event)
{
    const auto positionOf = [this](const QMouseEvent *mouse) {
        return platform::positionOn(mouse->globalPosition(), m_toolbar->screen()).toPoint();
    };
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        // 不能用的按钮不处理鼠标，点击会传到工具栏。
        if (mouse->button() != Qt::LeftButton
            || qobject_cast<QToolButton *>(m_area->childAt(mouse->position().toPoint())))
            return false;
        m_grabPos = positionOf(mouse) - m_toolbar->mapToGlobal(QPoint());
        return true;
    }
    case QEvent::MouseMove:
        if (!m_grabPos)
            return false;
        // 工具栏跟着鼠标移动，所以按全局坐标计算。
        emit dragged(positionOf(static_cast<QMouseEvent *>(event)) - *m_grabPos);
        return true;
    case QEvent::MouseButtonRelease:
        if (!m_grabPos || static_cast<QMouseEvent *>(event)->button() != Qt::LeftButton)
            return false;
        m_grabPos.reset();
        emit finished();
        return true;
    default:
        return false;
    }
}

void showShortcutInToolTip(QAction *action, const QString &detail)
{
    QString toolTip = action->text();
    if (const QKeySequence shortcut = action->shortcut(); !shortcut.isEmpty())
        toolTip += u'\t' + ui::shortcutText(shortcut);
    if (!detail.isEmpty())
        toolTip += u'\n' + detail;
    action->setToolTip(toolTip);
}

} // namespace stasis
