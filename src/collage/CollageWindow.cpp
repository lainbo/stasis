#include "collage/CollageWindow.h"

#include "collage/Canvas.h"
#include "collage/Document.h"
#include "collage/ImageList.h"
#include "collage/Overlap.h"
#include "collage/SettingsPanel.h"
#include "output/ImageOutput.h"
#include "platform/ScreenCapture.h"
#include "platform/Windowing.h"
#include "ui/Alerts.h"
#include "ui/Colors.h"
#include "ui/DropHint.h"
#include "ui/Icon.h"
#include "ui/Motion.h"
#include "ui/Panel.h"
#include "ui/ShortcutField.h"

#include <QAction>
#include <QClipboard>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGuiApplication>
#include <QImageReader>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QToolButton>
#include <QUrl>
#include <QtConcurrentMap>

#include <algorithm>
#include <chrono>

namespace stasis::collage {

using namespace std::chrono_literals;

namespace {

constexpr QSize kSize(1100, 720);
constexpr QSize kMinSize(990, 560);
// 窗口的标题栏，和窗口与屏幕边缘之间至少留的空隙。
constexpr int kScreenMargin = 60;
constexpr int kLeftWidth = 170;
// 右边的宽度。有的语言放不下，那时右边和整个窗口都加宽，画布不变。
constexpr int kRightWidth = 256;
constexpr int kMargin = 10;
constexpr int kRightMargin = 18;
constexpr int kZoomWidth = 44;
constexpr int kButtonSpacing = 2;
// 合成的提示和画布上边的距离。
constexpr int kSuggestionMargin = 12;
constexpr auto kDoneTime = 1500ms;
constexpr auto kDirectoryKey = "collage/lastDirectory";

QString withShortcut(const QString &name, const QKeySequence &shortcut)
{
    return name + u'\t' + ui::shortcutText(shortcut);
}

QStringList localFiles(const QMimeData &data)
{
    QStringList paths;
    for (const QUrl &url : data.urls()) {
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    }
    return paths;
}

// 会弹出对话框时带省略号。
QString saveText()
{
    return output::savesDirectly() ? CollageWindow::tr("collage.save") : CollageWindow::tr("collage.saveAs");
}

QPointer<CollageWindow> openWindow;

} // namespace

void showCollage(const QList<QImage> &images)
{
    if (!openWindow)
        openWindow = new CollageWindow;
    openWindow->add(images);
    openWindow->bringToFront();
}

bool closeCollage()
{
    if (!openWindow)
        return true;
    // 正在问要不要保存时再关一次，close() 也返回 true，所以看窗口还在不在。
    openWindow->close();
    return !openWindow->isVisible();
}

CollageWindow *collageWindow()
{
    return openWindow;
}

CollageWindow::CollageWindow()
    : m_colorSpace(platform::screenColorSpace(screen()))
    , m_document(new Document(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("collage.title"));
    // 点空白处时接收焦点，结束在输入框里的输入。
    setFocusPolicy(Qt::ClickFocus);
    setAcceptDrops(true);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(createLeftSide());
    layout->addLayout(createMiddle(), 1);
    layout->addLayout(createRightSide());
    const QSize extra(m_rightWidth - kRightWidth, 0);
    setMinimumSize(kMinSize + extra);
    resize((kSize + extra).boundedTo(screen()->availableGeometry().size() - QSize(kScreenMargin, kScreenMargin)));

    new QShortcut(QKeySequence::Close, this, this, &QWidget::close);
    new QShortcut(QKeySequence::Paste, this, this, [this] {
        // 剪贴板清空以后可能没有数据。
        if (const QMimeData *data = QGuiApplication::clipboard()->mimeData())
            addFrom(*data);
    });
    m_removeShortcut = new QShortcut(this);
    m_removeShortcut->setKeys({Qt::Key_Delete, Qt::Key_Backspace});
    connect(m_removeShortcut, &QShortcut::activated, this,
            [this] { m_document->change([this](Collage &collage) { collage.remove(m_document->selected()); }); });

    m_doneTimer.setSingleShot(true);
    m_doneTimer.setInterval(kDoneTime);
    connect(&m_doneTimer, &QTimer::timeout, this, &CollageWindow::updateExportNames);
    connect(m_document, &Document::changed, this, &CollageWindow::refresh);
    refresh();
    updateExportNames();
    m_dropHint = new ui::DropHint(tr("collage.drop"), this);
}

QLayout *CollageWindow::createLeftSide()
{
    m_list = new ImageList(m_document, this);
    m_list->setFixedWidth(kLeftWidth - 2 * kMargin);
    connect(m_list, &ImageList::joinClicked, this, &CollageWindow::joinAt);
    QPushButton *addButton = new QPushButton(tr("collage.add"), this);
    connect(addButton, &QPushButton::clicked, this, &CollageWindow::chooseFiles);

    auto *layout = new QVBoxLayout;
    layout->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
    layout->addWidget(m_list, 1);
    layout->addWidget(addButton);
    return layout;
}

QLayout *CollageWindow::createMiddle()
{
    m_canvas = new Canvas(m_document, this);

    m_suggestion = new QWidget(this);
    m_suggestion->setObjectName(QStringLiteral("suggestion"));
    ui::applyPanelStyle(m_suggestion);
    m_suggestionText = new QLabel(m_suggestion);
    auto *joinButton = new QPushButton(tr("collage.join"), m_suggestion);
    connect(joinButton, &QPushButton::clicked, this, [this] { joinAt(m_suggested); });
    auto *laterButton = new QPushButton(tr("collage.join.later"), m_suggestion);
    laterButton->setToolTip(tr("collage.join.later.hint"));
    connect(laterButton, &QPushButton::clicked, this, &CollageWindow::dismissSuggestion);
    auto *suggestionLayout = new QHBoxLayout(m_suggestion);
    suggestionLayout->setContentsMargins(12, 8, 8, 8);
    suggestionLayout->setSpacing(kMargin);
    suggestionLayout->addWidget(m_suggestionText);
    suggestionLayout->addWidget(joinButton);
    suggestionLayout->addWidget(laterButton);

    auto *bar = new QWidget(this);
    ui::applyPanelStyle(bar);
    auto *left = new QHBoxLayout;
    left->setSpacing(kButtonSpacing);
    m_undoAction = addButton(left, QStringLiteral(":/icons/undo.svg"), tr("command.undo"),
                             QKeySequence::keyBindings(QKeySequence::Undo));
    connect(m_undoAction, &QAction::triggered, m_document, &Document::undo);
    m_redoAction = addButton(left, QStringLiteral(":/icons/redo.svg"), tr("command.redo"),
                             QKeySequence::keyBindings(QKeySequence::Redo));
    connect(m_redoAction, &QAction::triggered, m_document, &Document::redo);
    left->addStretch();

    m_size = new QLabel(this);
    m_size->setObjectName(QStringLiteral("size"));

    auto *right = new QHBoxLayout;
    right->setSpacing(kButtonSpacing);
    right->addStretch();
    connect(addButton(right, QStringLiteral(":/icons/zoom-out.svg"), tr("collage.zoomOut")), &QAction::triggered,
            m_canvas, &Canvas::zoomOut);
    auto *zoom = new QLabel(this);
    zoom->setObjectName(QStringLiteral("zoom"));
    zoom->setFixedWidth(kZoomWidth);
    zoom->setAlignment(Qt::AlignCenter);
    const auto showZoom = [this, zoom] { zoom->setText(tr("collage.zoom").arg(qRound(m_canvas->zoom() * 100))); };
    connect(m_canvas, &Canvas::zoomChanged, zoom, showZoom);
    showZoom();
    right->addWidget(zoom);
    connect(addButton(right, QStringLiteral(":/icons/zoom-in.svg"), tr("collage.zoomIn")), &QAction::triggered,
            m_canvas, &Canvas::zoomIn);
    connect(addButton(right, {}, tr("collage.zoomToFit")), &QAction::triggered, m_canvas, &Canvas::zoomToFit);
    QAction *actualSize = addButton(right, {}, QStringLiteral("1:1"));
    actualSize->setToolTip(tr("collage.actualSize.hint"));
    connect(actualSize, &QAction::triggered, m_canvas, [this] { m_canvas->setZoom(1); });

    auto *barLayout = new QGridLayout(bar);
    const int padding = ui::panelShape().padding;
    barLayout->setContentsMargins(padding + 2, padding, padding + 2, padding);
    // 两边一样宽，尺寸才在正中。
    barLayout->setColumnStretch(0, 1);
    barLayout->setColumnStretch(2, 1);
    barLayout->addLayout(left, 0, 0);
    barLayout->addWidget(m_size, 0, 1);
    barLayout->addLayout(right, 0, 2);

    // 提示叠在画布上面，出现时画布的大小不变。
    auto *layout = new QGridLayout;
    layout->setSpacing(0);
    layout->setRowMinimumHeight(0, kSuggestionMargin);
    layout->setRowStretch(2, 1);
    layout->addWidget(m_canvas, 0, 0, 3, 1);
    layout->addWidget(m_suggestion, 1, 0, Qt::AlignHCenter);
    auto *barArea = new QHBoxLayout;
    barArea->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
    barArea->addWidget(bar);
    layout->addLayout(barArea, 3, 0);
    return layout;
}

QLayout *CollageWindow::createRightSide()
{
    auto *settings = new SettingsPanel(m_document, m_colorSpace, this);
    m_rightWidth = std::max(kRightWidth, settings->neededWidth() + 2 * kRightMargin);
    settings->setFixedWidth(m_rightWidth - 2 * kRightMargin);
    connect(settings, &SettingsPanel::snappingChanged, m_canvas, &Canvas::setSnapping);
    // 窗口放不下全部设置时可以滚动。滚动条占用右边的空隙，不挡住设置。
    auto *content = new QWidget;
    auto *contentLayout = new QHBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    contentLayout->addWidget(settings);
    contentLayout->addStretch();
    auto *scrollArea = new QScrollArea(this);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    scrollArea->setWidget(content);
    scrollArea->setFixedWidth(m_rightWidth - kRightMargin);

    const auto createButton = [this](const QString &name, QKeySequence::StandardKey key, auto run) {
        QPushButton *button = new QPushButton({}, this);
        button->setToolTip(withShortcut(name, key));
        connect(button, &QPushButton::clicked, this, run);
        // 按钮不能用时快捷键也没有作用。改按钮的文字会清掉它自己的快捷键，所以不用 setShortcut()。
        new QShortcut(key, this, button, &QPushButton::click);
        return button;
    };
    m_copyButton = createButton(tr("collage.copy"), QKeySequence::Copy, &CollageWindow::copy);
    m_saveButton = createButton(tr("collage.save"), QKeySequence::Save, &CollageWindow::save);
    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, kRightMargin, 0);
    buttons->setSpacing(kMargin);
    buttons->addWidget(m_copyButton, 1);
    buttons->addWidget(m_saveButton, 1);

    auto *layout = new QVBoxLayout;
    layout->setContentsMargins(kRightMargin, kRightMargin, 0, kRightMargin);
    layout->setSpacing(kMargin);
    layout->addWidget(scrollArea, 1);
    layout->addLayout(buttons);
    return layout;
}

QAction *CollageWindow::addButton(QHBoxLayout *layout, const QString &icon, const QString &name,
                                  const QList<QKeySequence> &shortcuts)
{
    auto *action = new QAction(icon.isEmpty() ? QIcon() : ui::createIcon(icon), name, this);
    action->setShortcuts(shortcuts);
    action->setToolTip(withShortcut(name, action->shortcut()));
    QToolButton *button = ui::createPanelButton(this);
    // macOS 的工具按钮用小一号的字，明确设置大小才会改掉。
    QFont font = this->font();
    font.setPointSizeF(font.pointSizeF());
    button->setFont(font);
    button->setDefaultAction(action);
    layout->addWidget(button);
    return action;
}

bool CollageWindow::event(QEvent *event)
{
    // 可能刚在设置里改了要不要直接保存。
    if (event->type() == QEvent::WindowActivate)
        updateExportNames();
    return QWidget::event(event);
}

void CollageWindow::closeEvent(QCloseEvent *event)
{
    if (!confirmClose()) {
        event->ignore();
        return;
    }
    QWidget::closeEvent(event);
    platform::leaveFront();
}

bool CollageWindow::confirmClose()
{
    const Collage &collage = m_document->collage();
    if (collage.items().isEmpty() || collage == m_saved)
        return true;
    // 退出 Stasis 时，窗口可能在其他程序的后面。
    bringToFront();
    const ui::SaveChoice choice = ui::askToSave(tr("collage.close"), tr("collage.close.detail"), saveText());
    return choice == ui::SaveChoice::Save ? save() : choice == ui::SaveChoice::Discard;
}

void CollageWindow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    const QColor color = palette().color(QPalette::WindowText);
    const int right = width() - m_rightWidth;
    painter.fillRect(0, 0, kLeftWidth, height(), ui::withOpacity(color, 0.04));
    painter.fillRect(kLeftWidth - 1, 0, 1, height(), ui::withOpacity(color, 0.1));
    painter.fillRect(right, 0, 1, height(), ui::withOpacity(color, 0.1));
}

void CollageWindow::bringToFront()
{
    setWindowState(windowState() & ~Qt::WindowMinimized);
    platform::showInFront(this);
}

void CollageWindow::add(const QList<QImage> &images)
{
    if (images.isEmpty())
        return;
    QList<QImage> pixels;
    for (const QImage &image : images) {
        pixels.append(output::toScreenshotPixels(image, m_colorSpace));
        pixels.last().setDevicePixelRatio(1);
    }
    m_document->change([&pixels](Collage &collage) { collage.add(pixels); });
    m_document->select(int(m_document->collage().items().size()) - 1);
}

void CollageWindow::chooseFiles()
{
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        patterns.append(QStringLiteral("*.") + QString::fromLatin1(format));
    QSettings settings;
    const QString directory =
        settings.value(kDirectoryKey, QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).toString();
    const QStringList paths = QFileDialog::getOpenFileNames(this, tr("collage.add.title"), directory,
                                                            tr("collage.add.filter").arg(patterns.join(u' ')));
    if (paths.isEmpty())
        return;
    settings.setValue(kDirectoryKey, QFileInfo(paths.first()).absolutePath());
    addRead(paths, QtConcurrent::blockingMapped<QList<QImage>>(paths, output::readImage));
}

void CollageWindow::addFrom(const QMimeData &mimeData)
{
    const QStringList paths = localFiles(mimeData);
    addRead(paths,
            paths.size() > 1 ? QtConcurrent::blockingMapped<QList<QImage>>(paths, output::readImage)
                             : QList<QImage>{output::imageIn(mimeData)});
}

void CollageWindow::addRead(const QStringList &paths, QList<QImage> images)
{
    QStringList unread;
    for (qsizetype i = 0; i < paths.size(); ++i) {
        if (images[i].isNull())
            unread.append(QFileInfo(paths[i]).fileName());
    }
    images.removeIf([](const QImage &image) { return image.isNull(); });
    add(images);
    if (unread.isEmpty())
        return;
    // 拖进来时要等这次拖放结束，否则文件所在的程序会一直等着。
    QMetaObject::invokeMethod(
        this,
        [this, unread] {
            bringToFront();
            ui::showWarning(tr("collage.unreadable").arg(unread.size()),
                            tr("collage.unreadable.detail").arg(unread.join(tr("list.separator"))));
        },
        Qt::QueuedConnection);
}

void CollageWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!event->mimeData()->hasImage() && localFiles(*event->mimeData()).isEmpty())
        return;
    event->acceptProposedAction();
    m_dropHint->showOver();
}

void CollageWindow::dragLeaveEvent(QDragLeaveEvent *)
{
    m_dropHint->hideHint();
}

void CollageWindow::dropEvent(QDropEvent *event)
{
    event->acceptProposedAction();
    m_dropHint->hideHint();
    addFrom(*event->mimeData());
}

void CollageWindow::refresh()
{
    const Collage &collage = m_document->collage();
    const bool hasImages = !collage.items().isEmpty();
    m_undoAction->setEnabled(m_document->canUndo());
    m_redoAction->setEnabled(m_document->canRedo());
    m_removeShortcut->setEnabled(m_document->selected() >= 0);
    m_copyButton->setEnabled(hasImages);
    m_saveButton->setEnabled(hasImages);
    const QSize size = collage.layOut().canvas;
    m_size->setText(hasImages ? QStringLiteral("%1 × %2 px").arg(size.width()).arg(size.height()) : QString());
    updateJoins();
}

void CollageWindow::updateExportNames()
{
    if (m_doneTimer.isActive())
        return;
    m_copyButton->setText(tr("collage.copy"));
    m_saveButton->setText(saveText());
}

void CollageWindow::copy()
{
    output::copyImage(m_document->collage().render());
    m_copyButton->setText(tr("collage.copied"));
    m_doneTimer.start();
}

bool CollageWindow::save()
{
    const Collage collage = m_document->collage();
    if (!output::saveImage(collage.render(), output::ImageKind::Collage))
        return false;
    m_saved = collage;
    m_saveButton->setText(tr("collage.saved"));
    m_doneTimer.start();
    return true;
}

CollageWindow::Pair CollageWindow::pairAt(int index) const
{
    const QList<Item> &items = m_document->collage().items();
    return std::minmax({items[index].image.cacheKey(), items[index + 1].image.cacheKey()});
}

bool CollageWindow::canJoin(int index)
{
    const Pair pair = pairAt(index);
    // 拖动时经过的每一对都去找会卡，松手以后再找。只记住能不能合成：横向的 Overlap 里有转过的整张图片，很占内存。
    if (!m_canJoin.contains(pair) && !m_document->isAdjusting()) {
        const QList<Item> &items = m_document->collage().items();
        m_canJoin.insert(pair, findOverlap(items[index].image, items[index + 1].image).has_value());
    }
    return m_canJoin.value(pair);
}

void CollageWindow::updateJoins()
{
    QList<int> joinable;
    for (int i = 0; i + 1 < m_document->collage().items().size(); ++i) {
        if (canJoin(i))
            joinable.append(i);
    }
    m_list->setJoinable(joinable);
    // 拖动和输入时提示不变，免得闪动。
    if (m_document->isAdjusting())
        return;
    const auto suggested =
        std::ranges::find_if(joinable, [this](int index) { return !m_dismissed.contains(pairAt(index)); });
    if (suggested == joinable.cend()) {
        m_suggestion->hide();
        return;
    }
    m_suggested = *suggested;
    m_suggestionText->setText(tr("collage.join.suggestion").arg(m_suggested + 1).arg(m_suggested + 2));
    ui::fadeIn(m_suggestion);
}

void CollageWindow::joinAt(int index)
{
    const QList<Item> &items = m_document->collage().items();
    const QImage joined = join(*findOverlap(items[index].image, items[index + 1].image));
    m_document->change([index, &joined](Collage &collage) { collage.join(index, joined); });
    m_document->select(index);
}

void CollageWindow::dismissSuggestion()
{
    m_dismissed.insert(pairAt(m_suggested));
    updateJoins();
}

} // namespace stasis::collage
