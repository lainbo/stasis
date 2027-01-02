#include "settings/PageLayout.h"

#include "platform/Translation.h"
#include "ui/Colors.h"
#include "ui/Motion.h"
#include "ui/Style.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>

namespace stasis::settings {

namespace {

constexpr int kRowHeight = 46;
constexpr int kRowPadding = 9;
constexpr int kTitleHeight = 28;
// 名称和下面的说明之间的距离。
constexpr int kNoteSpacing = 3;

constexpr QSizeF kTrackSize(38, 22);
constexpr qreal kThumbSize = 18;
// 圆钮和轨道的边之间的空隙。
constexpr qreal kThumbInset = 2;
// 再长点了就不跟手，再短看不清颜色被拉开。
constexpr int kSwitchDuration = 180;
// 滚轮每转一格，页面用这么久滚到位。
constexpr int kScrollDuration = 200;

// 一行里的说明比名称小。Windows 上小于 12 像素的中文笔画会糊在一起。
#ifdef Q_OS_WIN
constexpr int kNoteSize = 12;
#else
constexpr int kNoteSize = 11;
#endif
// 标题下面的说明，和输入有误时的提示。
constexpr int kDetailSize = 12;

using platform::tr;

void setTextSize(QWidget *widget, int size)
{
    QFont font = widget->font();
    font.setPixelSize(size);
    widget->setFont(font);
}

// 占满一行的开关：左边是名称和说明，右边是轨道和圆钮。
class Switch : public QCheckBox {
public:
    Switch(const QString &name, const QString &note, QWidget *parent)
        : QCheckBox(name, parent)
        , m_thumb(this, 0.0)
    {
        setMinimumHeight(kRowHeight);
        setCursor(Qt::PointingHandCursor);
        QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        policy.setHeightForWidth(!note.isEmpty());
        setSizePolicy(policy);
        if (note.isEmpty())
            return;
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(kRowMargin, kRowPadding + fontMetrics().height() + kNoteSpacing,
                                   2 * kRowMargin + int(kTrackSize.width()), kRowPadding);
        layout->addWidget(createNote(note, this));
    }

    QSize sizeHint() const override
    {
        const int width = 3 * kRowMargin + fontMetrics().horizontalAdvance(text()) + int(kTrackSize.width());
        return {width, layout() ? layout()->sizeHint().height() : kRowHeight};
    }

protected:
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }

    // 用户切换时滑过去。
    void nextCheckState() override
    {
        QCheckBox::nextCheckState();
        m_thumb.play(isChecked() ? 1.0 : 0.0, kSwitchDuration, ui::easeOutEven());
    }

    // 显示已有的设置时直接停在那里。
    void checkStateSet() override
    {
        QCheckBox::checkStateSet();
        m_thumb.jump(isChecked() ? 1.0 : 0.0);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(palette().color(QPalette::WindowText));
        const QRect name = rect().adjusted(kRowMargin, 0, -kRowMargin, 0);
        painter.drawText(layout() ? QRect(name.x(), kRowPadding, name.width(), fontMetrics().height()) : name,
                         Qt::AlignVCenter, text());

        const QRectF track(QPointF(width() - kRowMargin - kTrackSize.width(), (height() - kTrackSize.height()) / 2),
                           kTrackSize);
        painter.setPen(Qt::NoPen);
        painter.setOpacity(isEnabled() ? 1 : 0.4);
        const qreal radius = track.height() / 2;
        const qreal on = m_thumb.value();
        // 全部盖住以后不画，半透明时不会透出来。
        if (on < 1) {
            painter.setBrush(ui::withOpacity(palette().color(QPalette::Active, QPalette::WindowText), 0.15));
            painter.drawRoundedRect(track, radius, radius);
        }
        const QRectF thumb(track.x() + kThumbInset + on * (track.width() - 2 * kThumbInset - kThumbSize),
                           track.y() + kThumbInset, kThumbSize, kThumbSize);
        // 圆钮拉着一层颜色从左边展开，越往右越深，还没到的地方露出底槽。
        QRectF pulled = track;
        pulled.setRight(thumb.right() + kThumbInset);
        painter.setBrush(ui::withOpacity(palette().color(QPalette::Accent), on));
        painter.drawRoundedRect(pulled, radius, radius);
        ui::drawShadow(&painter, thumb, kThumbSize / 2);
        painter.setBrush(Qt::white);
        painter.drawEllipse(thumb);
        if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange))
            ui::drawFocus(&painter, rect().adjusted(3, 3, -3, -3), 8, palette());
    }

private:
    // 圆钮在左边时是 0，在右边时是 1。
    ui::Motion m_thumb;
};

// 文件夹的位置。放不下时省略中间，鼠标停在上面显示完整的。
class PathLabel : public QLabel {
public:
    explicit PathLabel(QWidget *parent)
        : QLabel(parent)
    {
        setForegroundRole(QPalette::PlaceholderText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setTextSize(this, kNoteSize);
    }

    void setPath(const QString &path)
    {
        setToolTip(QDir::toNativeSeparators(path));
        elide();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        elide();
    }

private:
    void elide() { setText(fontMetrics().elidedText(toolTip(), Qt::ElideMiddle, width())); }
};

} // namespace

Card::Card(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
}

void Card::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    ui::drawCard(&painter, rect(), palette());
    for (int i = 1; i < layout()->count(); ++i) {
        const QRect row = layout()->itemAt(i)->geometry();
        painter.fillRect(row.left() + kRowMargin, row.top(), row.width() - 2 * kRowMargin, 1, ui::lineColor(palette()));
    }
}

ScrollingContent::ScrollingContent()
    : m_scroll(this, 0, [this] { verticalScrollBar()->setValue(int(m_scroll.value())); })
{
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    // 滚动条的位置一直留着，出现时内容不会变窄。
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    layout->setContentsMargins(kMargin, 0, kMargin - verticalScrollBar()->sizeHint().width(), kMargin);
    layout->setSpacing(kSpacing);
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWidget(content);
}

QVBoxLayout *ScrollingContent::contentLayout() const
{
    return static_cast<QVBoxLayout *>(widget()->layout());
}

void ScrollingContent::scrollTo(QWidget *row)
{
    // 内容重新排好位置以后才能滚动到它。
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    m_scroll.stop();
    ensureWidgetVisible(row);
}

void ScrollingContent::wheelEvent(QWheelEvent *event)
{
    // macOS 按像素给出的滚动本来就是连续的，来自触摸板，或者 Mos 这类让滚轮变平滑的软件。再加一段动画，它停下以后
    // 页面还会多滑一点。Mos 的滚动没有阶段，不能靠 phase() 分辨。按住 Ctrl 或 Shift 时 Qt 一次滚一页。
    if (event->source() == Qt::MouseEventSynthesizedBySystem
        || event->modifiers().testAnyFlags(Qt::ControlModifier | Qt::ShiftModifier)) {
        QScrollArea::wheelEvent(event);
        return;
    }
    QScrollBar *bar = verticalScrollBar();
    // 上一格还没滚到位又转了一格时，两格的距离加在一起。
    const int from = m_scroll.state() == QAbstractAnimation::Running ? m_target : bar->value();
    // 每格滚动的距离和 Qt 直接滚动时一样。
    const int distance = event->angleDelta().y() * QApplication::wheelScrollLines() * bar->singleStep()
        / QWheelEvent::DefaultDeltasPerStep;
    m_target = std::clamp(from - distance, bar->minimum(), bar->maximum());
    m_scroll.jump(bar->value());
    m_scroll.play(m_target, kScrollDuration, ui::easeOut());
}

QLabel *createHeading(const QString &text, int size, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setPixelSize(size);
    font.setWeight(size == kTextSize ? QFont::DemiBold : QFont::Bold);
    label->setFont(font);
    return label;
}

QLabel *createDetail(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setForegroundRole(QPalette::PlaceholderText);
    label->setWordWrap(true);
    setTextSize(label, kDetailSize);
    return label;
}

QLabel *createNote(const QString &text, QWidget *parent)
{
    QLabel *label = createDetail(text, parent);
    setTextSize(label, kNoteSize);
    return label;
}

QLabel *createProblem(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName("problem");
    label->setWordWrap(true);
    setTextSize(label, kDetailSize);
    QPalette palette;
    palette.setColor(QPalette::WindowText, ui::kPrimaryColor);
    label->setPalette(palette);
    label->hide();
    return label;
}

QPushButton *createButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QLabel *addGroup(QVBoxLayout *layout, const QString &title, const QString &detail)
{
    if (layout->count() > 0)
        layout->addSpacing(kGroupSpacing - kSpacing);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(4);
    layout->addLayout(texts);
    texts->addWidget(createHeading(title, kTextSize, layout->parentWidget()));
    if (detail.isEmpty())
        return nullptr;
    QLabel *label = createDetail(detail, layout->parentWidget());
    texts->addWidget(label);
    return label;
}

Card *addCard(QVBoxLayout *layout)
{
    auto *card = new Card(layout->parentWidget());
    layout->addWidget(card);
    return card;
}

QGridLayout *createRowLayout(QWidget *row)
{
    row->setMinimumHeight(kRowHeight);
    auto *layout = new QGridLayout(row);
    layout->setContentsMargins(kRowMargin, kRowPadding, kRowMargin, kRowPadding);
    layout->setHorizontalSpacing(kRowMargin);
    layout->setVerticalSpacing(kNoteSpacing);
    return layout;
}

QWidget *addRow(Card *card, const QString &name, QLabel *note, QWidget *control)
{
    auto *row = new QWidget(card);
    QGridLayout *layout = createRowLayout(row);
    layout->setColumnStretch(0, 1);
    layout->addWidget(new QLabel(name, row), 0, 0);
    if (note)
        layout->addWidget(note, 1, 0);
    layout->addWidget(control, 0, 1, note ? 2 : 1, 1, Qt::AlignVCenter);
    card->layout()->addWidget(row);
    return row;
}

QCheckBox *addOption(Card *card, const QString &name, const QString &note)
{
    auto *option = new Switch(name, note, card);
    card->layout()->addWidget(option);
    return option;
}

QLabel *addDirectory(Card *card, const QString &dialogTitle, QString (*directory)(),
                     void (*setDirectory)(const QString &))
{
    auto *label = new PathLabel(card);
    QPushButton *button = createButton(tr("settings.changeDirectory"), card);
    addRow(card, tr("settings.saveTo"), label, button);
    label->setPath(directory());
    QObject::connect(button, &QPushButton::clicked, label, [label, dialogTitle, directory, setDirectory] {
        const QString path = QFileDialog::getExistingDirectory(label, dialogTitle, directory());
        if (path.isEmpty())
            return;
        setDirectory(path);
        label->setPath(directory());
    });
    return label;
}

QVBoxLayout *createHeader(QWidget *page, const QString &title, QPushButton *button, const QString &detail)
{
    auto *titleLayout = new QHBoxLayout;
    QLabel *heading = createHeading(title, kTitleSize, page);
    // 有没有按钮，标题都在同样的高度。
    heading->setMinimumHeight(kTitleHeight);
    titleLayout->addWidget(heading, 1);
    if (button)
        titleLayout->addWidget(button);
    auto *header = new QVBoxLayout;
    header->setContentsMargins(kMargin, 22, kMargin, 0);
    header->setSpacing(6);
    header->addLayout(titleLayout);
    if (!detail.isEmpty())
        header->addWidget(createDetail(detail, page));
    header->addSpacing(kSpacing);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addLayout(header);
    return header;
}

} // namespace stasis::settings
