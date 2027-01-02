#include "settings/Segments.h"

#include "ui/Colors.h"
#include "ui/Style.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QRadioButton>

#include <algorithm>
#include <cmath>

namespace stasis::settings {

namespace {

constexpr qreal kRadius = 8;
// 滑块和底槽的边之间的空隙。
constexpr qreal kInset = 2;
constexpr int kMinWidth = 62;
constexpr int kPadding = 14;

} // namespace

void drawSegments(QPainter *painter, const QRectF &area, const QRectF &thumb, const QPalette &palette)
{
    painter->setPen(Qt::NoPen);
    painter->setBrush(ui::controlColor(palette));
    painter->drawRoundedRect(area, kRadius, kRadius);
    const QRectF inside = thumb.adjusted(kInset, kInset, -kInset, -kInset);
    ui::drawShadow(painter, inside, kRadius - kInset);
    painter->setBrush(palette.color(QPalette::Light));
    painter->drawRoundedRect(inside, kRadius - kInset, kRadius - kInset);
}

QColor segmentTextColor(const QRectF &segment, const QRectF &thumb, const QPalette &palette)
{
    const qreal distance = std::abs(thumb.center().x() - segment.center().x()) / segment.width();
    return ui::mixed(palette.color(QPalette::WindowText), palette.color(QPalette::PlaceholderText),
                     std::min(distance, 1.0));
}

// 只画文字，底槽和滑块由外面画。
class Segments::Segment : public QRadioButton {
public:
    Segment(const QString &name, const Segments *row)
        : QRadioButton(name)
        , m_row(row)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        QFont font = this->font();
        font.setWeight(QFont::Medium);
        setFont(font);
    }

    QSize sizeHint() const override
    {
        return {std::max(fontMetrics().horizontalAdvance(text()) + 2 * kPadding, kMinWidth), kSegmentHeight};
    }

protected:
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(segmentTextColor(geometry(), m_row->m_thumb.rect(), palette()));
        painter.drawText(rect(), Qt::AlignCenter, text());
        if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange))
            ui::drawFocus(&painter, rect(), kRadius, palette());
    }

private:
    const Segments *m_row;
};

Segments::Segments(const QStringList &names, int chosen, QWidget *parent)
    : QWidget(parent)
    , m_thumb(this, QRectF(), [this] {
        update();
        for (QAbstractButton *segment : std::as_const(m_segments))
            segment->update();
    })
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    int width = 0;
    for (const QString &name : names) {
        auto *segment = new Segment(name, this);
        segment->setChecked(m_segments.size() == chosen);
        layout->addWidget(segment);
        width = std::max(width, segment->sizeHint().width());
        // 旁白切换选项时没有 clicked()。
        connect(segment, &QAbstractButton::toggled, this, [this, segment, index = int(m_segments.size())](bool on) {
            if (!on)
                return;
            m_thumb.play(QRectF(segment->geometry()), kSegmentSlideDuration, ui::easeInOut());
            emit this->chosen(index);
        });
        m_segments.append(segment);
    }
    // 每个一样宽。
    setFixedWidth(width * int(names.size()));
}

void Segments::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layout()->activate();
    m_thumb.jump(QRectF((*std::ranges::find_if(m_segments, &QAbstractButton::isChecked))->geometry()));
}

void Segments::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    drawSegments(&painter, rect(), m_thumb.rect(), palette());
}

} // namespace stasis::settings
