#include "settings/ShortcutsPage.h"

#include "capture/GlobalShortcuts.h"
#include "capture/Shortcuts.h"
#include "platform/GlobalHotkey.h"
#include "settings/PageLayout.h"
#include "settings/Segments.h"
#include "settings/ShortcutRow.h"
#include "ui/Alerts.h"
#include "ui/Motion.h"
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

// 切换标签页的按钮。系统画的标签在窗口不在前台时看不出选中了哪个，所以自己画，切换时底色条平滑滑动。
class TabBar : public QTabBar {
public:
    explicit TabBar(QWidget *parent)
        : QTabBar(parent)
        , m_indicator(this, QRectF())
    {
        QFont font = this->font();
        font.setWeight(QFont::Medium);
        setFont(font);
        setCursor(Qt::PointingHandCursor);
    }

    // 在下方列表抓完快照之后再启动滑动，避免第一帧被抓图阻塞导致跳帧。
    void slideTo(int index) { m_indicator.play(QRectF(tabRect(index)), kSegmentSlideDuration, ui::easeInOut()); }

protected:
    QSize tabSizeHint(int index) const override { return {QTabBar::tabSizeHint(index).width(), kSegmentHeight}; }

    void resizeEvent(QResizeEvent *event) override
    {
        QTabBar::resizeEvent(event);
        m_indicator.jump(QRectF(tabRect(currentIndex())));
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        drawSegments(&painter, rect(), m_indicator.rect(), palette());
        for (int i = 0; i < count(); ++i) {
            painter.setPen(segmentTextColor(tabRect(i), m_indicator.rect(), palette()));
            painter.drawText(tabRect(i), Qt::AlignCenter, tabText(i));
        }
    }

private:
    ui::Motion m_indicator;
};

QString takenProblem(const QKeySequence &shortcut)
{
    return ShortcutsPage::tr("settings.shortcuts.unavailable").arg(ui::shortcutText(shortcut));
}

QString usedProblem(const QKeySequence &shortcut, const QString &use)
{
    return ShortcutsPage::tr("settings.shortcuts.used").arg(ui::shortcutText(shortcut), use);
}

} // namespace

ShortcutsPage::ShortcutsPage(GlobalShortcuts *globalShortcuts)
    : m_globalShortcuts(globalShortcuts)
    , m_tabs(new TabBar(this))
    , m_stack(new QStackedWidget(this))
{
    QPushButton *restoreButton = createButton(tr("settings.shortcuts.restoreAll"), this);
    restoreButton->setObjectName("restoreDefaults");
    QVBoxLayout *header =
        createHeader(this, tr("settings.shortcuts.title"), restoreButton, tr("settings.shortcuts.hint"));
    header->addWidget(m_tabs);
    header->addSpacing(kSpacing);

    const auto addTab = [&](const QString &name) {
        auto *content = new ScrollingContent;
        m_tabs->addTab(name);
        m_stack->addWidget(content);
        return content->contentLayout();
    };
    QVBoxLayout *capture = addTab(tr("settings.shortcuts.capture"));
    addGroup(capture, tr("settings.shortcuts.global"), tr("settings.shortcuts.global.hint"));
    addShortcuts(capture, globalCommands());
    addGroup(capture, tr("settings.shortcuts.beforeSelection"), tr("settings.shortcuts.beforeSelection.hint"));
    addShortcuts(capture, beforeSelectionCommands());
    addGroup(capture, tr("settings.shortcuts.afterSelection"), tr("settings.shortcuts.afterSelection.hint"));
    addShortcuts(capture, outputCommands());
    capture->addStretch();
    QVBoxLayout *tools = addTab(tr("settings.shortcuts.annotation"));
    tools->addWidget(createDetail(tr("settings.shortcuts.annotation.hint"), tools->parentWidget()));
    addShortcuts(tools, toolCommands());
    tools->addStretch();
    // 点标签时接收焦点，正在等用户按键的框就会取消。
    m_tabs->setFocusPolicy(Qt::StrongFocus);
    connect(m_tabs, &QTabBar::currentChanged, m_stack, [this](int index) {
        ui::crossfadeSwitch(m_stack, index);
        static_cast<TabBar *>(m_tabs)->slideTo(index);
    });
    layout()->addWidget(m_stack);

    const auto updateRestoreButton = [this, restoreButton] {
        restoreButton->setEnabled(std::ranges::any_of(m_rows, [](const ShortcutRow *row) {
            return Shortcuts::shared()->shortcut(row->command()) != row->command().defaultShortcut;
        }));
    };
    updateRestoreButton();
    connect(Shortcuts::shared(), &Shortcuts::changed, this, updateRestoreButton);
    connect(restoreButton, &QPushButton::clicked, this, &ShortcutsPage::restoreDefaults);
}

void ShortcutsPage::addShortcuts(QVBoxLayout *layout, const QList<Command> &commands)
{
    Card *card = addCard(layout);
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
        connect(row, &ShortcutRow::restoreRequested, this, [this, row] {
            change(row, row->command().defaultShortcut);
            // 恢复不了时接着用原来的。恢复以后空出来的键，可能是另一个功能的默认键。
            m_globalShortcuts->registerAll();
        });
    }
}

void ShortcutsPage::change(ShortcutRow *row, const QKeySequence &shortcut)
{
    if (const QString problem = problemWith(row->command(), shortcut); !problem.isEmpty())
        showProblem(row, problem);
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
        return tr("settings.shortcuts.needsModifier.macos");
#else
        return tr("settings.shortcuts.needsModifier.windows");
#endif
    }
    if (const QString use = Shortcuts::shared()->useOf(shortcut, command); !use.isEmpty())
        return usedProblem(shortcut, use);
    if (command.isGlobal && !m_globalShortcuts->hotkey(command)->setShortcut(shortcut))
        return takenProblem(shortcut);
    return {};
}

void ShortcutsPage::showProblem(ShortcutRow *row, const QString &problem)
{
    row->showProblem(problem);
    static_cast<ScrollingContent *>(m_stack->currentWidget())->scrollTo(row);
}

void ShortcutsPage::restoreDefaults()
{
    if (!ui::confirm(tr("settings.shortcuts.restoreAll.confirm"), tr("settings.shortcuts.restoreAll.detail"),
                     tr("settings.restoreDefaults")))
        return;
    Shortcuts::shared()->restoreDefaults();
    registerAll();
}

bool ShortcutsPage::registerAll()
{
    const QList<Command> failed = m_globalShortcuts->registerAll();
    for (const Command &command : failed) {
        const auto row = std::ranges::find(m_rows, command.settingsKey,
                                           [](const ShortcutRow *each) { return each->command().settingsKey; });
        // 用户可能在别的标签页里点的。
        m_tabs->setCurrentIndex(0);
        const QKeySequence shortcut = Shortcuts::shared()->shortcut(command);
        // 备份文件手动改过时，里面两个快捷键可能是同一个。
        const QString use = Shortcuts::shared()->useOf(shortcut, command);
        showProblem(*row, use.isEmpty() ? takenProblem(shortcut) : usedProblem(shortcut, use));
    }
    return !failed.isEmpty();
}

} // namespace stasis::settings
