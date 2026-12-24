#include "settings/ShortcutsPage.h"

#include "capture/GlobalShortcuts.h"
#include "capture/Shortcuts.h"
#include "platform/GlobalHotkey.h"
#include "settings/PageLayout.h"
#include "settings/ShortcutRow.h"
#include "ui/Alerts.h"
#include "ui/Colors.h"
#include "ui/ShortcutField.h"

#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabBar>
#include <QVBoxLayout>

#include <algorithm>

namespace stasis::settings {

namespace {

constexpr int kTabHeight = 28;
constexpr qreal kTabRadius = 8;

// 切换标签页的按钮。系统画的标签在窗口不在前台时看不出选中了哪个，所以自己画。
class TabBar : public QTabBar {
public:
    using QTabBar::QTabBar;

protected:
    QSize tabSizeHint(int index) const override { return {QTabBar::tabSizeHint(index).width(), kTabHeight}; }

    void paintEvent(QPaintEvent *) override
    {
        const QColor text = palette().color(QPalette::WindowText);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(ui::withOpacity(text, 0.05));
        painter.drawRoundedRect(rect(), kTabRadius, kTabRadius);
        painter.setBrush(ui::withOpacity(text, 0.12));
        painter.drawRoundedRect(tabRect(currentIndex()), kTabRadius, kTabRadius);
        for (int i = 0; i < count(); ++i) {
            painter.setPen(ui::withOpacity(text, i == currentIndex() ? 1 : kDetailOpacity));
            painter.drawText(tabRect(i), Qt::AlignCenter, tabText(i));
        }
    }
};

QString takenProblem(const QKeySequence &shortcut)
{
    return ShortcutsPage::tr("%1 不能用，可能被其他程序占用了，请换一个").arg(ui::shortcutText(shortcut));
}

} // namespace

ShortcutsPage::ShortcutsPage(GlobalShortcuts *globalShortcuts)
    : m_globalShortcuts(globalShortcuts)
    , m_tabs(new TabBar(this))
{
    auto *restoreButton = new QPushButton(tr("全部恢复默认"), this);
    restoreButton->setObjectName("restoreDefaults");
    QVBoxLayout *header =
        createHeader(this, tr("快捷键"), restoreButton, tr("点一下右边的按键，再按新的快捷键。按 Esc 取消。"));
    header->addWidget(m_tabs);
    header->addSpacing(kSpacing);

    auto *stack = new QStackedWidget(this);
    const auto addTab = [&](const QString &name) {
        auto *content = new ScrollingContent;
        m_tabs->addTab(name);
        stack->addWidget(content);
        return content->contentLayout();
    };
    QVBoxLayout *capture = addTab(tr("截图"));
    capture->addWidget(createHeading(tr("全局快捷键"), 1, this));
    addGroup(capture, tr("在任何程序里都能用"), globalCommands());
    capture->addSpacing(kGroupSpacing);
    capture->addWidget(createHeading(tr("处理截图"), 1, this));
    addGroup(capture, tr("选好截图区域后可用，显示鼠标指针在框选前也能用"), outputCommands());
    capture->addStretch();
    QVBoxLayout *tools = addTab(tr("标注"));
    addGroup(tools, tr("选好截图区域后，按一下打开，再按一下收起"), toolCommands());
    tools->addStretch();
    // 点标签时接收焦点，正在等用户按键的框就会取消。
    m_tabs->setFocusPolicy(Qt::StrongFocus);
    connect(m_tabs, &QTabBar::currentChanged, stack, &QStackedWidget::setCurrentIndex);
    layout()->addWidget(stack);

    const auto updateRestoreButton = [this, restoreButton] {
        restoreButton->setEnabled(std::ranges::any_of(m_rows, [](const ShortcutRow *row) {
            return Shortcuts::shared()->shortcut(row->command()) != row->command().defaultShortcut;
        }));
    };
    updateRestoreButton();
    connect(Shortcuts::shared(), &Shortcuts::changed, this, updateRestoreButton);
    connect(restoreButton, &QPushButton::clicked, this, &ShortcutsPage::restoreDefaults);
}

void ShortcutsPage::addGroup(QVBoxLayout *layout, const QString &detail, const QList<Command> &commands)
{
    QWidget *content = layout->parentWidget();
    layout->addWidget(createDetail(detail, content));
    auto *card = new Card(content);
    for (const Command &command : commands) {
        auto *row = new ShortcutRow(command, card);
        card->layout()->addWidget(row);
        m_rows.append(row);
        connect(row, &ShortcutRow::recordingChanged, this, [this](bool recording) {
            // 等用户按键时先停用，否则按下现在的截图快捷键会开始截图。
            if (recording)
                m_globalShortcuts->unregisterAll();
            else
                m_globalShortcuts->registerAll();
        });
        connect(row, &ShortcutRow::entered, this, [this, row](const QKeySequence &shortcut) { change(row, shortcut); });
    }
    layout->addWidget(card);
}

void ShortcutsPage::change(ShortcutRow *row, const QKeySequence &shortcut)
{
    if (const QString problem = problemWith(row->command(), shortcut); !problem.isEmpty())
        row->showProblem(problem);
    else
        row->accept(shortcut);
}

QString ShortcutsPage::problemWith(const Command &command, const QKeySequence &shortcut) const
{
    if (shortcut.isEmpty())
        return {};
    if (command.isGlobal && !(shortcut[0].keyboardModifiers() & ~Qt::ShiftModifier)
        && !isFunctionKey(shortcut[0].key())) {
#ifdef Q_OS_MACOS
        return tr("要加上 ⌘、⌃ 或 ⌥，否则会影响打字");
#else
        return tr("要加上 Ctrl 或 Alt，否则会影响打字");
#endif
    }
    if (const QString use = Shortcuts::shared()->useOf(shortcut, command); !use.isEmpty())
        return tr("%1 已用于“%2”，请换一个").arg(ui::shortcutText(shortcut), use);
    if (command.isGlobal && !m_globalShortcuts->hotkey(command)->setShortcut(shortcut))
        return takenProblem(shortcut);
    return {};
}

void ShortcutsPage::restoreDefaults()
{
    if (!ui::confirm(tr("全部恢复默认？"), tr("截图和标注的快捷键都会变回默认的，不能撤销。"), tr("恢复默认")))
        return;
    Shortcuts::shared()->restoreDefaults();
    for (const Command &command : m_globalShortcuts->registerAll()) {
        const auto row = std::ranges::find(m_rows, command.settingsKey,
                                           [](const ShortcutRow *each) { return each->command().settingsKey; });
        (*row)->showProblem(takenProblem(command.defaultShortcut));
        // 用户可能在别的标签页里点的。
        m_tabs->setCurrentIndex(0);
    }
}

} // namespace stasis::settings
