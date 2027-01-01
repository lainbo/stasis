#include "settings/SettingsWindow.h"

#include "platform/Windowing.h"
#include "settings/AboutPage.h"
#include "settings/AppearancePage.h"
#include "settings/CapturePage.h"
#include "settings/GeneralPage.h"
#include "settings/Icon.h"
#include "settings/MosaicPage.h"
#include "settings/PageLayout.h"
#include "settings/RecordingPage.h"
#include "settings/ShortcutsPage.h"
#include "settings/ToolbarPage.h"
#include "settings/UpdatePage.h"
#include "ui/Colors.h"
#include "ui/Motion.h"
#include "ui/Style.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyledItemDelegate>

#include <algorithm>
#include <cmath>

namespace stasis::settings {

namespace {

constexpr int kMenuWidth = 188;
constexpr int kMinHeight = 360;
// 刚打开时的高度，放不下的页面可以滚动，用户也可以拉高。
constexpr int kDefaultHeight = 660;
constexpr int kMenuMargin = 10;
constexpr int kMenuItemHeight = 32;
// 上下两项的底色之间的空隙。
constexpr int kMenuItemGap = 2;
constexpr int kMenuItemPadding = 10;
constexpr qreal kMenuItemRadius = 7;
constexpr qreal kMenuHoverOpacity = 0.06;
constexpr int kSlideDuration = 240;
// 窗口的标题栏，和窗口与屏幕边缘之间至少留的空隙。
constexpr int kScreenMargin = 60;

// 画左边菜单里的一项：图标和名称。选中的底色条由 SidebarMenu 平滑滑动绘制，文字的颜色跟着它变。
class MenuItemDelegate : public QStyledItemDelegate {
public:
    MenuItemDelegate(const ui::Motion &indicator, QObject *parent)
        : QStyledItemDelegate(parent)
        , m_indicator(indicator)
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect cell = option.rect.adjusted(0, 0, 0, -kMenuItemGap);
        const QColor text = option.palette.color(QPalette::WindowText);
        const qreal distance = std::abs(m_indicator.rect().y() - cell.y()) / kMenuItemHeight;
        if (option.state.testFlag(QStyle::State_MouseOver)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(ui::withOpacity(text, kMenuHoverOpacity * std::min(distance, 1.0)));
            painter->drawRoundedRect(cell, kMenuItemRadius, kMenuItemRadius);
        }
        const QColor color = ui::mixed(Qt::white, text, std::min(distance, 1.0));
        const QRect content = cell.adjusted(kMenuItemPadding, 0, -kMenuItemPadding, 0);
        drawIcon(painter, {content.left(), content.center().y() - kIconSize.height() / 2 + 1},
                 index.data(Qt::DecorationRole).value<QIcon>(), color);
        painter->setPen(color);
        painter->drawText(content.adjusted(kIconSize.width() + kMenuItemPadding, 0, 0, 0), Qt::AlignVCenter,
                          index.data().toString());
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {0, kMenuItemHeight}; }

private:
    const ui::Motion &m_indicator;
};

// 左侧导航菜单，选中项的底色在切换时平滑滑动。
class SidebarMenu : public QListWidget {
public:
    explicit SidebarMenu(QWidget *parent)
        : QListWidget(parent)
        , m_indicator(this, rowRect(0), [this] { viewport()->update(); })
    {
        setFixedWidth(kMenuWidth - 2 * kMenuMargin);
        setFrameShape(QFrame::NoFrame);
        viewport()->setAutoFillBackground(false);
        viewport()->setAttribute(Qt::WA_Hover);
        setItemDelegate(new MenuItemDelegate(m_indicator, this));
    }

    // 直接停到 row，不播滑动动画。用于刚打开和换语言重建。
    void jumpToRow(int row)
    {
        const QSignalBlocker blocker(this);
        setCurrentRow(row);
        m_indicator.jump(rowRect(row));
    }

    // 在右侧页面快照抓完之后再启动滑动，避免第一帧被抓图卡顿吃掉。
    void slideTo(int row) { m_indicator.play(rowRect(row), kSlideDuration, ui::easeInOut()); }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(QPalette::Accent));
        painter.drawRoundedRect(m_indicator.rect(), kMenuItemRadius, kMenuItemRadius);
        painter.end();
        QListWidget::paintEvent(event);
    }

private:
    static QRectF rowRect(int row)
    {
        return QRectF(0, qreal(row) * kMenuItemHeight, kMenuWidth - 2 * kMenuMargin, kMenuItemHeight - kMenuItemGap);
    }

    ui::Motion m_indicator;
};

} // namespace

SettingsWindow::SettingsWindow(GlobalShortcuts *globalShortcuts, CaptureHistory &history, ScreenshotArchive &archive,
                               update::Updater *updater)
    : m_globalShortcuts(globalShortcuts)
    , m_history(history)
    , m_archive(archive)
    , m_updater(updater)
{
    setAttribute(Qt::WA_DeleteOnClose);
    m_titleBarHeight = platform::blendTitleBar(this);
    QFont font = this->font();
    font.setPixelSize(kTextSize);
    setFont(font);
    // 点空白处时接收焦点，正在等用户按键的框就会取消。
    setFocusPolicy(Qt::ClickFocus);
    new QShortcut(QKeySequence::Close, this, this, &QWidget::close);
    createContent();
    setMinimumHeight(kMinHeight);
    // 有的语言里一行文字较长，sizeHint() 会比 kPageWidth 要求的更宽。
    resize(minimumSizeHint().width(), std::min(kDefaultHeight, screen()->availableGeometry().height() - kScreenMargin));
}

void SettingsWindow::createContent()
{
    setWindowTitle(tr("settings.title"));
    auto *menu = new SidebarMenu(this);
    auto *pages = new QStackedWidget(this);
    pages->setMinimumWidth(kPageWidth);

    new QListWidgetItem(QIcon(QStringLiteral(":/icons/keyboard.svg")), tr("settings.shortcuts.title"), menu);
    pages->addWidget(new ShortcutsPage(m_globalShortcuts));
    new QListWidgetItem(QIcon(QStringLiteral(":/icons/capture.svg")), tr("settings.screenshots.title"), menu);
    pages->addWidget(new CapturePage(m_history, m_archive));
    new QListWidgetItem(QIcon(QStringLiteral(":/icons/toolbar.svg")), tr("settings.toolbar.title"), menu);
    pages->addWidget(new ToolbarPage);
    new QListWidgetItem(QIcon(QStringLiteral(":/icons/smart-mosaic.svg")), tr("settings.mosaic.title"), menu);
    pages->addWidget(new MosaicPage);
    new QListWidgetItem(QIcon(QStringLiteral(":/icons/record.svg")), tr("settings.recordings.title"), menu);
    pages->addWidget(new RecordingPage);
    new QListWidgetItem(QIcon(QStringLiteral(":/icons/appearance.svg")), tr("settings.appearance.title"), menu);
    pages->addWidget(new AppearancePage);
    new QListWidgetItem(QIcon(QStringLiteral(":/icons/general.svg")), tr("settings.general.title"), menu);
    pages->addWidget(new GeneralPage);
    m_updates = new QListWidgetItem(QIcon(QStringLiteral(":/icons/update.svg")), tr("settings.updates.title"), menu);
    pages->addWidget(new UpdatePage(m_updater));
    new QListWidgetItem(QIcon(QStringLiteral(":/icons/about.svg")), tr("settings.about.title"), menu);
    pages->addWidget(new AboutPage);
    menu->jumpToRow(0);
    connect(menu, &QListWidget::currentRowChanged, pages, [menu, pages](int row) {
        ui::crossfadeSwitch(pages, row);
        menu->slideTo(row);
    });
    m_menu = menu;

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(kMenuMargin, 0, 0, 0);
    layout->setSpacing(kMenuMargin);
    auto *menuLayout = new QVBoxLayout;
    menuLayout->setContentsMargins(0, std::max(m_titleBarHeight, kMenuMargin), 0, kMenuMargin);
    menuLayout->addWidget(menu);
    layout->addLayout(menuLayout);
    layout->addWidget(pages);
}

void SettingsWindow::showUpdates()
{
    m_menu->setCurrentItem(m_updates);
}

void SettingsWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::LanguageChange)
        return;
    const int page = m_menu->currentRow();
    // 用键盘换语言时可以接着换。
    const QString language = QStringLiteral("language");
    const bool choosesWithKeyboard = focusWidget() && focusWidget()->objectName() == language;
    qDeleteAll(findChildren<QWidget *>(Qt::FindDirectChildrenOnly));
    delete layout();
    createContent();
    static_cast<SidebarMenu *>(m_menu)->jumpToRow(page);
    findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly)->setCurrentIndex(page);
    if (choosesWithKeyboard)
        findChild<QComboBox *>(language)->setFocus();
}

void SettingsWindow::closeEvent(QCloseEvent *event)
{
    // 正在等用户按键的框会取消。
    setFocus();
    QWidget::closeEvent(event);
    platform::leaveFront();
}

void SettingsWindow::paintEvent(QPaintEvent *)
{
    QPainter(this).fillRect(0, 0, kMenuWidth, height(), palette().color(QPalette::AlternateBase));
}

} // namespace stasis::settings
