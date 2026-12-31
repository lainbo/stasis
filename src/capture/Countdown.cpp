#include "capture/Countdown.h"

#include "capture/AreaFrame.h"
#include "capture/FloatingWindow.h"
#include "capture/PanelLayout.h"
#include "capture/Shortcuts.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"
#include "ui/Icon.h"
#include "ui/Panel.h"

#include <QAbstractButton>
#include <QCursor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>

namespace stasis {

namespace {

constexpr int kDialSize = 88;
constexpr int kDialRadius = 18;
constexpr int kRingSize = 64;
constexpr int kRingWidth = 3;
constexpr int kNumberSize = 32;
constexpr int kCloseSize = 36;

} // namespace

// 中间是还剩几秒，外面的圆环越来越短。鼠标移上去时数字换成叉，点一下取消。
class Countdown::Dial : public QAbstractButton {
public:
    explicit Dial(int seconds)
        : m_duration(seconds * 1000)
    {
        makeFloating(this, Qt::Tool | Qt::WindowDoesNotAcceptFocus);
        setObjectName(QStringLiteral("countdown"));
        resize(kDialSize, kDialSize);
        setTime(m_duration);
    }

    void setTime(int time)
    {
        m_time = time;
        setText(QString::number((time + 999) / 1000));
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto [background, field, text] = ui::panelColors();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(ui::withOpacity(text, 0.12));
        painter.setBrush(background);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), kDialRadius, kDialRadius);

        QRect ring(0, 0, kRingSize, kRingSize);
        ring.moveCenter(rect().center());
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ui::withOpacity(text, 0.12), kRingWidth));
        painter.drawEllipse(ring);
        painter.setPen(QPen(kAccent, kRingWidth, Qt::SolidLine, Qt::RoundCap));
        // 从正上方顺时针画，单位是 1/16 度。
        painter.drawArc(ring, 90 * 16, -360 * 16 * m_time / m_duration);

        // 用户在用别的程序，macOS 上收不到鼠标离开的事件。倒数时一直在重绘，每次都看鼠标现在的位置。
        if (rect().contains(mapFromGlobal(QCursor::pos()))) {
            QRect cross(0, 0, kCloseSize, kCloseSize);
            cross.moveCenter(rect().center());
            ui::createIcon(QStringLiteral(":/icons/close.svg")).paint(&painter, cross);
            return;
        }
        QFont font = this->font();
        font.setPixelSize(kNumberSize);
        font.setWeight(QFont::DemiBold);
        painter.setFont(font);
        painter.setPen(text);
        // 按数字的高度居中。每种字体在上面和下面留的空白不一样多，按整行居中会偏。
        const QFontMetricsF metrics(font);
        painter.drawText(
            QPointF((width() - metrics.horizontalAdvance(this->text())) / 2, (height() + metrics.capHeight()) / 2),
            this->text());
    }

private:
    const int m_duration;
    int m_time = 0;
};

Countdown::Countdown(int seconds, const QRect &screen, const QRectF &area, QObject *parent)
    : QObject(parent)
    , m_dial(std::make_unique<Dial>(seconds))
    , m_time(this)
{
    addScreen(screen, area);
    const QRect visible = area.toAlignedRect() & QRect(QPoint(), screen.size());
    QRect place(screen.topLeft() + panelPosition(m_dial->size(), visible, screen.size()), m_dial->size());
    // 刚点过的“开始”也在这个角上。让开鼠标，才看得到数字，多点一下也不会取消。
    if (place.contains(QCursor::pos()))
        place.translate(-place.width(), 0);
    m_dial->move(place.topLeft());
    m_time.setObjectName(QStringLiteral("countdownTime"));
    m_time.setSingleShot(true);
    m_time.setTimerType(Qt::PreciseTimer);
    m_time.setInterval(seconds * 1000);
    connect(&m_time, &QTimer::timeout, this, &Countdown::finished);
    connect(m_dial.get(), &QAbstractButton::clicked, this, &Countdown::canceled);
    connect(&m_cancelKey, &platform::GlobalHotkey::activated, this, &Countdown::canceled);
}

Countdown::~Countdown() = default;

void Countdown::addScreen(const QRect &screen, const QRectF &area)
{
    auto &frame = m_frames.emplace_back(std::make_unique<AreaFrame>(screen));
    frame->setObjectName(QStringLiteral("countdownFrame"));
    frame->setArea(area, false);
}

void Countdown::start()
{
    for (const auto &frame : m_frames)
        showFloating(frame.get());
    platform::prepareRecordingControl(m_dial.get());
    m_dial->show();
    m_cancelKey.setShortcut(kLeaveKeys.first());
    m_time.start();
    m_refresh = platform::watchScreenRefresh([this](int) { m_dial->setTime(m_time.remainingTime()); });
}

void Countdown::stop()
{
    m_cancelKey.setShortcut({});
    m_time.stop();
    m_refresh.reset();
    m_dial->hide();
    for (const auto &frame : m_frames)
        frame->hide();
}

} // namespace stasis
