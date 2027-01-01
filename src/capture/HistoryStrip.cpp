#include "capture/HistoryStrip.h"

#include "capture/FloatingWindow.h"
#include "capture/PinnedImage.h"
#include "capture/ScreenshotArchive.h"
#include "capture/Shortcuts.h"
#include "output/ImageOutput.h"
#include "platform/Glass.h"
#include "platform/ScreenCapture.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"
#include "ui/Icon.h"
#include "ui/Motion.h"
#include "ui/Panel.h"
#include "ui/ScaledImage.h"
#include "ui/Style.h"

#include <QAbstractButton>
#include <QApplication>
#include <QColorSpace>
#include <QCursor>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <optional>

namespace stasis {

using namespace std::chrono_literals;

namespace {

constexpr int kHeight = 240;
constexpr int kMinWidth = 460;
// 最多占屏幕宽度的多少。
constexpr qreal kMaxWidthRatio = 0.8;
// 离屏幕上边多远。
constexpr int kTopGap = 10;
constexpr int kOpenSlide = 22;
constexpr int kCloseSlide = 12;
constexpr int kOpenDuration = 240;
constexpr int kCloseDuration = 140;
// 打开时透明度在前 48% 时长内就拉满到 1，让玻璃质感先清透显实，再由上下位移轻缓落停。
constexpr qreal kOpenFadeSpan = 0.48;
constexpr qreal kButtonsSlide = 4.0;
constexpr int kCornerRadius = 22;
constexpr int kMargin = 18;
constexpr int kCardGap = 12;
constexpr QSize kPictureSize(210, 150);
constexpr int kPictureRadius = 10;
constexpr int kCaptionHeight = 28;
constexpr int kCaptionFontSize = 12;
constexpr int kTitleFontSize = 14;
// 缩略图的像素是显示大小的两倍。显示缩放更大的屏幕上也按两倍显示，不会变小。
constexpr qreal kMaxThumbnailScale = 2;
// “已复制”显示多久。
constexpr auto kCopiedTime = 1200ms;

// 现在开着的横条，正在收起的不算。
QPointer<HistoryStrip> current;

QFont fontOfSize(QFont font, int size, QFont::Weight weight = QFont::Normal)
{
    font.setPixelSize(size);
    font.setWeight(weight);
    return font;
}

QString caption(const ScreenshotArchive::Entry &entry)
{
    const QDateTime time = QDateTime::fromMSecsSinceEpoch(entry.time);
    const bool isToday = time.date() == QDate::currentDate();
    return QStringLiteral("%1 × %2 · %3")
        .arg(entry.size.width())
        .arg(entry.size.height())
        .arg(time.toString(isToday ? QStringLiteral("HH:mm") : QStringLiteral("MM-dd HH:mm")));
}

// 横着滚动的一排，不显示滚动条。普通的滚轮只能上下滚，也用来横着滚。
class CardList : public QScrollArea {
public:
    explicit CardList(QWidget *parent)
        : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidgetResizable(true);
        setFocusPolicy(Qt::NoFocus);
        viewport()->setAutoFillBackground(false);
    }

protected:
    void wheelEvent(QWheelEvent *event) override
    {
        // 触摸板给出手指移动的距离，滚轮只有转过的角度。
        const QPoint delta = event->pixelDelta().isNull() ? event->angleDelta() : event->pixelDelta();
        const int distance = std::abs(delta.x()) > std::abs(delta.y()) ? delta.x() : delta.y();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - distance);
    }
};

} // namespace

// 一张历史截图：缩略图，下面写着大小和时间。鼠标停在上面时淡入三个按钮，边框柔和加亮。
class HistoryStrip::Card : public QAbstractButton {
public:
    Card(HistoryStrip *strip, const ScreenshotArchive::Entry &entry, QWidget *parent)
        : QAbstractButton(parent)
        , m_strip(strip)
        , m_time(entry.time)
        , m_buttons(ui::createPanelField(this))
        , m_hover(this, 0.0,
                  [this] {
                      if (m_buttons->isVisible())
                          placeButtons();
                      update();
                  })
        , m_copied(this, 0.0)
    {
        setObjectName(QStringLiteral("historyCard"));
        setText(caption(entry));
        setFixedSize(kPictureSize.width(), kPictureSize.height() + kCaptionHeight);
        setFont(fontOfSize(font(), kCaptionFontSize));
        setFocusPolicy(Qt::NoFocus);
        connect(this, &QAbstractButton::clicked, strip, [strip, this] { strip->copy(this); });

        connect(&m_hover, &QVariantAnimation::finished, this, [this] {
            if (!m_buttons->isVisible()) {
                m_leavingButtons = {};
                update();
            }
        });

        auto *layout = new QHBoxLayout(m_buttons);
        layout->setContentsMargins(2, 2, 2, 2);
        layout->setSpacing(2);
        const auto addButton = [this, layout](const QString &name, const QString &icon, const QString &toolTip) {
            QToolButton *button = ui::createPanelButton(m_buttons);
            button->setObjectName(name);
            button->setIcon(ui::createIcon(icon));
            button->setToolTip(toolTip);
            layout->addWidget(button);
            return button;
        };
        connect(addButton(QStringLiteral("pin"), QStringLiteral(":/icons/pin.svg"),
                          tr("history.pin") + u'\n' + tr("history.pin.detail")),
                &QToolButton::clicked, strip, [strip, this] { strip->pin(this); });
        connect(addButton(QStringLiteral("save"), QStringLiteral(":/icons/save.svg"), tr("history.save")),
                &QToolButton::clicked, strip, [strip, this] { strip->save(this); });
        connect(addButton(QStringLiteral("delete"), QStringLiteral(":/icons/trash.svg"), tr("history.delete")),
                &QToolButton::clicked, strip, [this] { m_strip->m_archive.remove(m_time); });
        m_buttons->hide();
    }

    qint64 time() const { return m_time; }

    void setCopied(bool copied)
    {
        setProperty("copied", copied);
        // 点下就立刻有一点反馈，再平滑到完全显示。
        if (copied)
            m_copied.jump(std::max(m_copied.value(), 0.2));
        m_copied.play(copied ? 1.0 : 0.0, copied ? 120 : 180, ui::easeOut());
    }

protected:
    void enterEvent(QEnterEvent *) override
    {
        m_leavingButtons = {};
        m_buttons->adjustSize();
        placeButtons();
        ui::fadeIn(m_buttons, 140);
        m_hover.play(1.0, ui::kFadeInDuration, ui::easeOut());
    }

    void leaveEvent(QEvent *) override
    {
        // 先抓取操作栏快照再立即隐藏真实按钮，既保持无延迟状态切换，又让视觉平滑下沉淡出。
        m_leavingButtons = ui::captureSnapshot(m_buttons).pixmap;
        m_buttons->hide();
        m_hover.play(0.0, ui::kFadeOutDuration, ui::easeExit());
    }

    void paintEvent(QPaintEvent *) override
    {
        // 滚动到看得见时才读，张数多时也马上就能打开。
        if (!m_thumbnail)
            loadThumbnail();
        const QColor text = ui::panelColors().text;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRect picture(QPoint(), kPictureSize);
        painter.setPen(Qt::NoPen);
        painter.setBrush(ui::withOpacity(text, 0.06));
        painter.drawRoundedRect(picture, kPictureRadius, kPictureRadius);

        const qreal scale = painter.deviceTransform().m11();
        QBrush brush(m_thumbnail->scaledTo((QSizeF(m_shownSize) * scale).toSize()));
        brush.setTransform(QTransform::fromTranslate(m_imagePos.x(), m_imagePos.y()).scale(1 / scale, 1 / scale));
        // 图片圆角裁剪路径在 loadThumbnail() 里算好一次，悬停 120Hz 重绘时不再每帧求交。
        painter.fillPath(m_imageArea, brush);

        painter.setPen(ui::withOpacity(text, 0.15 + 0.25 * m_hover.value()));
        painter.setBrush(ui::withOpacity(Qt::black, 0.55 * m_copied.value()));
        painter.drawRoundedRect(QRectF(picture).adjusted(0.5, 0.5, -0.5, -0.5), kPictureRadius, kPictureRadius);
        if (!m_leavingButtons.isNull()) {
            painter.save();
            painter.setOpacity(m_hover.value());
            painter.drawPixmap(
                QPointF((width() - m_buttons->width()) / 2.0,
                        kPictureSize.height() - m_buttons->height() - 6 + kButtonsSlide * (1.0 - m_hover.value())),
                m_leavingButtons);
            painter.restore();
        }
        if (m_copied.value() > 0) {
            painter.save();
            painter.setOpacity(m_copied.value());
            painter.setPen(Qt::white);
            painter.setFont(fontOfSize(font(), kTitleFontSize, QFont::Bold));
            painter.drawText(picture, Qt::AlignCenter, tr("history.copied"));
            painter.restore();
        }

        painter.setPen(ui::withOpacity(text, 0.85));
        painter.setFont(font());
        painter.drawText(rect().adjusted(0, kPictureSize.height(), 0, 0), Qt::AlignCenter, this->text());
    }

private:
    void placeButtons()
    {
        m_buttons->move((width() - m_buttons->width()) / 2,
                        kPictureSize.height() - m_buttons->height() - 6
                            + qRound(kButtonsSlide * (1.0 - m_hover.value())));
    }

    void loadThumbnail()
    {
        const QImage image = m_strip->m_archive.thumbnail(m_time);
        // 横条开着的时候，用户把文件删掉了。
        if (image.isNull())
            QMetaObject::invokeMethod(
                m_strip, [strip = m_strip, time = m_time] { strip->m_archive.remove(time); }, Qt::QueuedConnection);
        m_thumbnail.emplace(output::toScreenshotPixels(image, platform::screenColorSpace(screen())));
        const QSizeF size = QSizeF(image.size()) / std::min(devicePixelRatio(), kMaxThumbnailScale);
        m_shownSize = size.scaled(size.boundedTo(kPictureSize), Qt::KeepAspectRatio).toSize();
        QRect shown(QPoint(), m_shownSize);
        shown.moveCenter(QRect(QPoint(), kPictureSize).center());
        m_imagePos = shown.topLeft();
        // 图片碰到底板的圆角时跟着变圆。
        QPainterPath plate;
        plate.addRoundedRect(QRect(QPoint(), kPictureSize), kPictureRadius, kPictureRadius);
        QPainterPath area;
        area.addRect(shown);
        m_imageArea = plate & area;
    }

    HistoryStrip *const m_strip;
    const qint64 m_time;
    QWidget *const m_buttons;
    // 鼠标在上面时是 1。
    ui::Motion m_hover;
    // “已复制”的不透明度。
    ui::Motion m_copied;
    // 鼠标离开后还在淡出的三个按钮。
    QPixmap m_leavingButtons;
    // 没有读过时为空。
    std::optional<ui::ScaledImage> m_thumbnail;
    QSize m_shownSize;
    QPoint m_imagePos;
    QPainterPath m_imageArea;
};

void HistoryStrip::toggle(ScreenshotArchive &archive)
{
    if (current && current->isVisible()) {
        current->closeAnimated();
        return;
    }
    current = new HistoryStrip(archive, screenAt(QCursor::pos())->availableGeometry());
    current->m_hasGlass = platform::prepareGlassWindow(current, kCornerRadius);
    current->openAnimated();
}

void HistoryStrip::closeUnpinned()
{
    if (current && !current->m_keepOpen->isChecked()) {
        // 截图前立即收起，不播淡出动画，免得截进画面里。
        HistoryStrip *strip = current;
        current = nullptr;
        strip->close();
    }
}

void HistoryStrip::closeAll()
{
    current = nullptr;
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *strip = qobject_cast<HistoryStrip *>(window))
            delete strip;
    }
}

HistoryStrip::HistoryStrip(ScreenshotArchive &archive, const QRect &available)
    : m_archive(archive)
    , m_available(available)
    , m_title(new QLabel(this))
    , m_hint(new QLabel(this))
    , m_keepOpen(ui::createPanelButton(this))
    , m_close(ui::createPanelButton(this))
    , m_list(new CardList(this))
    , m_empty(new QLabel(this))
    , m_motion(this, 0.0, [this] { place(); })
{
    makeFloating(this, Qt::Tool | Qt::WindowDoesNotAcceptFocus);
    setObjectName(QStringLiteral("historyStrip"));
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_ShowWithoutActivating);
    // 横条从不接收键盘，Qt 默认不在这样的窗口上显示提示。
    setAttribute(Qt::WA_AlwaysShowToolTips);
    ui::applyPanelControlStyle(this);

    connect(&m_motion, &QVariantAnimation::finished, this, [this] {
        if (m_closingFrom)
            close();
        else
            move(x(), restTop());
    });

    m_title->setObjectName(QStringLiteral("title"));
    m_title->setFont(fontOfSize(font(), kTitleFontSize, QFont::Bold));
    m_hint->setObjectName(QStringLiteral("detail"));
    m_hint->setFont(fontOfSize(font(), kCaptionFontSize));
    m_keepOpen->setObjectName(QStringLiteral("keepOpen"));
    m_keepOpen->setIcon(ui::createIcon(QStringLiteral(":/icons/keep-open.svg")));
    m_keepOpen->setCheckable(true);
    connect(m_keepOpen, &QToolButton::toggled, this, &HistoryStrip::setPinned);
    m_close->setObjectName(QStringLiteral("close"));
    m_close->setIcon(ui::createIcon(QStringLiteral(":/icons/close.svg")));
    connect(m_close, &QToolButton::clicked, this, &HistoryStrip::closeAnimated);
    m_empty->setObjectName(QStringLiteral("empty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);

    m_empty->setMargin(kMargin);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(kMargin, 0, kMargin, 0);
    header->setSpacing(4);
    header->addWidget(m_title);
    header->addSpacing(4);
    header->addWidget(m_hint);
    header->addStretch();
    header->addWidget(m_keepOpen);
    header->addWidget(m_close);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(8);
    layout->addLayout(header);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_empty, 1);

    m_copiedTimer.setSingleShot(true);
    m_copiedTimer.callOnTimeout(this, [this] {
        if (m_copied)
            m_copied->setCopied(false);
    });
    connect(&m_escape, &platform::GlobalHotkey::activated, this, &HistoryStrip::closeAnimated);
    connect(&archive, &ScreenshotArchive::changed, this, &HistoryStrip::refresh);
    setTexts();
    setPinned(false);
    refresh();
}

int HistoryStrip::restTop() const
{
    return m_available.y() + kTopGap - contentsMargins().top();
}

void HistoryStrip::setTexts()
{
    m_title->setText(tr("history.title"));
    m_hint->setText(tr("history.hint"));
    m_keepOpen->setToolTip(tr("history.keepOpen") + u'\n' + tr("history.keepOpen.detail"));
    m_close->setToolTip(tr("history.close"));
}

void HistoryStrip::refresh()
{
    const QList<ScreenshotArchive::Entry> entries = m_archive.entries();
    auto *content = new QWidget;
    auto *layout = new QHBoxLayout(content);
    // 滚动时图片一直到横条的边上才看不见，所以两边的空白放在里面。
    layout->setContentsMargins(kMargin, 0, kMargin, 0);
    layout->setSpacing(kCardGap);
    layout->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    for (const ScreenshotArchive::Entry &entry : entries)
        layout->addWidget(new Card(this, entry, content));

    // 新截的一张要看得见，删掉一张时停在原来的地方。
    const qint64 newest = entries.isEmpty() ? 0 : entries.first().time;
    const int scrolled = newest > m_newest ? 0 : m_list->horizontalScrollBar()->value();
    m_newest = newest;
    // 放进图片时 Qt 按窗口的位置找鼠标停在哪个按钮上，所以先移动窗口。
    const QMargins margins = contentsMargins();
    const int wanted = std::max(content->sizeHint().width(), kMinWidth);
    const int contentWidth = std::min(wanted, static_cast<int>(m_available.width() * kMaxWidthRatio));
    const int width = contentWidth + margins.left() + margins.right();
    const int height = kHeight + margins.top() + margins.bottom();
    // Windows 上的 move() 按带边框的窗口计算，位置和大小要一起设置。
    setGeometry(m_available.x() + (m_available.width() - width) / 2, restTop() - qRound(m_place.offset), width, height);
    // 可能正在处理旧的一张上面的点击，不能马上销毁它。
    if (QWidget *old = m_list->takeWidget())
        old->deleteLater();
    m_list->setWidget(content);
    // setWidget() 会让它填上不透明的底色。
    content->setAutoFillBackground(false);
    m_list->setVisible(!entries.isEmpty());
    m_hint->setVisible(!entries.isEmpty());
    m_empty->setText(m_archive.isEnabled() ? tr("history.empty") : tr("history.off"));
    m_empty->setVisible(entries.isEmpty());

    this->layout()->activate();
    m_list->horizontalScrollBar()->setValue(scrolled);
}

bool HistoryStrip::fadesOpacity() const
{
#ifdef Q_OS_WIN
    return !m_hasGlass;
#else
    return true;
#endif
}

void HistoryStrip::openAnimated()
{
    m_awaitingFirstPaint = true;
    playOpening();
    show();
}

void HistoryStrip::playOpening()
{
    m_motion.jump(0.0);
    m_motion.play(1.0, kOpenDuration, QEasingCurve::Linear);
}

void HistoryStrip::closeAnimated()
{
    if (current == this)
        current = nullptr;
    // 马上交还按键并停止接收点击和更新，淡出期间不挡用户操作。
    disconnect(&m_archive, nullptr, this, nullptr);
    setPinned(true);
    setEnabled(false);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_closingFrom = m_place;
    m_motion.jump(0.0);
    m_motion.play(1.0, kCloseDuration, ui::easeExit());
}

void HistoryStrip::place()
{
    const qreal progress = m_motion.value();
    if (m_closingFrom)
        m_place = {m_closingFrom->offset + kCloseSlide * progress, m_closingFrom->opacity * (1.0 - progress)};
    else
        m_place = {kOpenSlide * (1.0 - ui::easeOutSoft().valueForProgress(progress)),
                   ui::easeOut().valueForProgress(std::min(1.0, progress / kOpenFadeSpan))};
    platform::setWindowTop(this, restTop() - m_place.offset);
    if (fadesOpacity())
        setWindowOpacity(m_place.opacity);
}

void HistoryStrip::setPinned(bool pinned)
{
    if (pinned) {
        m_escape.setShortcut({});
        m_outsideClicks.reset();
        qApp->removeEventFilter(this);
        return;
    }
    // 键盘一直在用户的程序那里，只能用全局快捷键接收 Esc。
    m_escape.setShortcut(kLeaveKeys.first());
    m_outsideClicks = platform::watchOutsideClicks([this](Qt::MouseButton, const QPoint &) { closeAnimated(); });
    qApp->installEventFilter(this);
}

bool HistoryStrip::eventFilter(QObject *object, QEvent *event)
{
    const auto *widget = qobject_cast<QWidget *>(object);
    if (event->type() == QEvent::MouseButtonPress && widget && widget->window() != this)
        closeAnimated();
    return false;
}

QImage HistoryStrip::read(const Card *card)
{
    const QImage image = m_archive.image(card->time());
    if (image.isNull())
        m_archive.remove(card->time());
    return image;
}

void HistoryStrip::copy(Card *card)
{
    const QImage image = read(card);
    if (image.isNull())
        return;
    output::copyImage(image);
    if (m_copied)
        m_copied->setCopied(false);
    m_copied = card;
    card->setCopied(true);
    m_copiedTimer.start(kCopiedTime);
    closeIfUnpinned();
}

void HistoryStrip::pin(const Card *card)
{
    const QImage image = read(card);
    if (image.isNull())
        return;
    closeIfUnpinned();
    PinnedImage::createCentered(image, screen()->geometry().center(), screen())->showPinned();
}

void HistoryStrip::save(const Card *card)
{
    const QImage image = read(card);
    if (image.isNull())
        return;
    closeIfUnpinned();
    output::saveImageFromBackground(image);
}

void HistoryStrip::closeIfUnpinned()
{
    if (!m_keepOpen->isChecked())
        closeAnimated();
}

void HistoryStrip::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        setTexts();
        refresh();
    }
}

void HistoryStrip::paintEvent(QPaintEvent *)
{
    if (std::exchange(m_awaitingFirstPaint, false)) {
        // 等首帧把可见卡片的缩略图全部解码缩放完毕后，再从 0 ms 重新起跑，避免首帧读盘吃掉动画前半段。
        QMetaObject::invokeMethod(
            this,
            [this] {
                if (!m_closingFrom && m_motion.state() == QAbstractAnimation::Running)
                    playOpening();
            },
            Qt::QueuedConnection);
    }
    if (m_hasGlass)
        return;
    const auto [background, field, text] = ui::panelColors();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(ui::withOpacity(text, ui::panelShape().borderOpacity));
    painter.setBrush(background);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), kCornerRadius, kCornerRadius);
}

} // namespace stasis
