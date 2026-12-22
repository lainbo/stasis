#include "capture/ScrollPreview.h"

#include "capture/PanelLayout.h"
#include "capture/ScrollStitcher.h"
#include "ui/Colors.h"
#include "ui/Panel.h"

#include <QImage>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTransform>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace stasis {

namespace {

// 缩略图垂直于滚动方向的宽度。
constexpr int kThickness = 120;
constexpr int kPadding = 8;
// 缩略图沿滚动方向最长多少，更长的长图只显示一段。
constexpr int kMaxLength = 400;

} // namespace

class ScrollPreview::Thumbnail : public QWidget {
public:
    Thumbnail(QWidget *parent, std::function<void(qreal)> onRequest)
        : QWidget(parent)
        , m_onRequest(std::move(onRequest))
    {
        setObjectName(QStringLiteral("thumbnail"));
    }

    void showImage(const ScrollStitcher &image, Qt::Orientation direction, int viewStart, int viewLength, int maxLength)
    {
        m_direction = direction;
        const QSize size = image.size();
        const qreal dpr = devicePixelRatio();
        // 很窄的选区不放大。看到的部分最多占缩略图的一半多，剩下的地方留给前后的内容。
        const qreal fitting = maxLength * 0.6 * size.width() / viewLength;
        const int thickness = std::max(1, qRound(std::min({qreal(kThickness), size.width() / dpr, fitting})));
        const qreal scale = thickness * dpr / size.width();
        const qreal total = size.height() * scale / dpr;
        const int length = std::clamp(qRound(total), 1, maxLength);
        // 和滚动条一样：看到的部分从头移到尾，方框也刚好从缩略图的一头移到另一头。
        const int hidden = size.height() - viewLength;
        const qreal ratio = hidden > 0 ? qreal(viewStart) / hidden : 0;
        m_viewLength = viewLength * scale / dpr;
        m_viewStart = ratio * (length - m_viewLength);
        const qreal from = viewStart * scale - m_viewStart * dpr;

        m_image = image.thumbnail(qRound(thickness * dpr), std::max(from, 0.0), qRound(length * dpr));
        if (direction == Qt::Horizontal)
            m_image = m_image.transformed(QTransform().rotate(-90));
        m_image.setDevicePixelRatio(dpr);
        const QSize shown(thickness, length);
        setFixedSize(direction == Qt::Vertical ? shown : shown.transposed());
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(QPointF(), m_image);
        QRectF view(0, m_viewStart, width(), m_viewLength);
        if (m_direction == Qt::Horizontal)
            view = QRectF(m_viewStart, 0, m_viewLength, height());
        painter.setPen(QPen(kAccent, 2));
        painter.drawRect(view.adjusted(1, 1, -1, -1));
    }

    void mousePressEvent(QMouseEvent *event) override { requestView(event); }
    void mouseMoveEvent(QMouseEvent *event) override { requestView(event); }

private:
    void requestView(QMouseEvent *event)
    {
        if (!event->buttons().testFlag(Qt::LeftButton))
            return;
        const bool vertical = m_direction == Qt::Vertical;
        const qreal pos = vertical ? event->position().y() : event->position().x();
        const qreal range = (vertical ? height() : width()) - m_viewLength;
        // 点的地方放到方框的正中。全部都看得见时没有可以翻的。
        if (range > 0)
            m_onRequest(std::clamp((pos - m_viewLength / 2) / range, 0.0, 1.0));
    }

    std::function<void(qreal)> m_onRequest;
    Qt::Orientation m_direction = Qt::Vertical;
    QImage m_image;
    // 看到的部分在缩略图里的位置，单位是逻辑像素。
    qreal m_viewStart = 0;
    qreal m_viewLength = 0;
};

ScrollPreview::ScrollPreview(QWidget *parent)
    : QWidget(parent)
    , m_thumbnail(new Thumbnail(this, [this](qreal ratio) { emit viewRequested(ratio); }))
    , m_size(new QLabel(this))
    , m_message(new QLabel(this))
{
    setObjectName(QStringLiteral("scrollPreview"));
    ui::applyPanelStyle(this);
    setCursor(Qt::ArrowCursor);
    m_size->setObjectName(QStringLiteral("size"));
    m_size->setAlignment(Qt::AlignCenter);
    m_message->setObjectName(QStringLiteral("message"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setFixedWidth(kThickness);
    m_message->setStyleSheet(QStringLiteral("color: %1").arg(ui::kPrimaryColor.name()));
    m_message->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(kPadding, kPadding, kPadding, kPadding);
    layout->setSpacing(4);
    // 窗口的大小始终等于内容的大小。
    layout->setSizeConstraint(QLayout::SetFixedSize);
    layout->addWidget(m_thumbnail, 0, Qt::AlignHCenter);
    layout->addWidget(m_size);
    layout->addWidget(m_message, 0, Qt::AlignHCenter);
}

QSize ScrollPreview::minimumSpace()
{
    return {180, 180};
}

void ScrollPreview::showImage(const ScrollStitcher &image, Qt::Orientation direction, int viewStart, int viewLength,
                              const QSize &available)
{
    const bool vertical = direction == Qt::Vertical;
    const QSize size = vertical ? image.size() : image.size().transposed();
    m_size->setText(QStringLiteral("%1 × %2").arg(size.width()).arg(size.height()));
    // 缩略图以外的空白和文字占用的高度。
    int others = kPadding * 2;
    if (vertical) {
        others += layout()->spacing() + m_size->sizeHint().height();
        if (!m_message->isHidden())
            others += layout()->spacing() + m_message->heightForWidth(kThickness);
    }
    const int space = (vertical ? available.height() : available.width()) - others;
    m_thumbnail->showImage(image, direction, viewStart, viewLength, std::min(space, kMaxLength));
    layout()->activate();
}

void ScrollPreview::setMessage(const QString &message)
{
    m_message->setText(message);
    m_message->setVisible(!message.isEmpty());
    layout()->activate();
}

} // namespace stasis
