#include "ui/DropHint.h"

#include "ui/Colors.h"

#include <QPainter>

namespace stasis::ui {

namespace {

constexpr int kDropBorder = 6;
constexpr qreal kDropOpacity = 0.3;
constexpr qreal kDropTextScale = 1.6;
// 第一帧就有一点蓝色反馈，再平滑拉到完全清晰。
constexpr qreal kInitialOpacity = 0.2;
constexpr int kFadeDuration = 140;

} // namespace

DropHint::DropHint(const QString &text, QWidget *parent)
    : QWidget(parent)
    , m_text(text)
    , m_opacity(this, kInitialOpacity)
{
    setObjectName(QStringLiteral("dropHint"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont font = this->font();
    font.setPointSizeF(font.pointSizeF() * kDropTextScale);
    font.setBold(true);
    setFont(font);
    hide();
}

void DropHint::showOver()
{
    setGeometry(parentWidget()->rect());
    raise();
    show();
    m_opacity.jump(kInitialOpacity);
    m_opacity.play(1.0, kFadeDuration, easeOut());
}

void DropHint::hideHint()
{
    m_opacity.stop();
    hide();
}

void DropHint::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(m_opacity.value());
    const QColor accent = palette().color(QPalette::Accent);
    painter.setPen(QPen(accent, kDropBorder, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.setBrush(withOpacity(accent, kDropOpacity));
    const qreal half = kDropBorder / 2.0;
    painter.drawRect(QRectF(rect()).adjusted(half, half, -half, -half));

    // 下面的画面什么颜色都可能有，文字垫上底色才看得清。
    QRect label = painter.boundingRect(rect(), Qt::AlignCenter, m_text).adjusted(-24, -14, 24, 14);
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent);
    painter.drawRoundedRect(label, label.height() / 2.0, label.height() / 2.0);
    painter.setPen(Qt::white);
    painter.drawText(label, Qt::AlignCenter, m_text);
}

} // namespace stasis::ui
