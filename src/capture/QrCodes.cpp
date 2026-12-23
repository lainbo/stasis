#include "capture/QrCodes.h"

#include "capture/PanelLayout.h"
#include "platform/ContentDetection.h"
#include "ui/Panel.h"

#include <QAction>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrentRun>

#include <algorithm>

namespace stasis {

namespace {

constexpr int kMarkerSize = 24;
constexpr qreal kDotRadius = 7;
// 内容太长时换行，太高时滚动。
constexpr int kMaxTextWidth = 300;
constexpr int kMaxTextHeight = 160;

// text 整个是网址时返回它，否则为空。
QUrl webAddress(const QString &text)
{
    const QUrl url(text.trimmed(), QUrl::StrictMode);
    const bool isWeb = url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http");
    return isWeb && !url.host().isEmpty() ? url : QUrl();
}

} // namespace

// 二维码正中的圆点。
class QrCodes::Marker : public QWidget {
public:
    // center 是二维码的正中，从图片的左上角算起。
    Marker(const QString &text, const QPoint &center, QWidget *parent)
        : QWidget(parent)
        , m_text(text)
        , m_center(center)
    {
        setObjectName(QStringLiteral("qrMarker"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFixedSize(kMarkerSize, kMarkerSize);
        // 和工具栏重叠时在它下面。
        lower();
    }

    const QString &text() const { return m_text; }
    QPoint center() const { return m_center; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        // 二维码是黑白的，白色的圈和深色的边把圆点和它分开。
        painter.setPen(QPen(QColor(0, 0, 0, 90), 1));
        painter.setBrush(Qt::white);
        painter.drawEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        painter.setPen(Qt::NoPen);
        painter.setBrush(kAccent);
        painter.drawEllipse(QRectF(rect()).center(), kDotRadius, kDotRadius);
    }

private:
    QString m_text;
    QPoint m_center;
};

// 显示二维码内容的面板。
class QrCodes::Card : public QWidget {
public:
    Card(QrCodes *codes, QWidget *parent)
        : QWidget(parent)
        , m_text(new QTextEdit(this))
        , m_open(ui::createPanelButton(this))
    {
        setObjectName(QStringLiteral("qrCard"));
        ui::applyPanelStyle(this);
        setCursor(Qt::ArrowCursor);
        // 面板的底色总是浅的，系统是深色外观时默认的文字是白色。
        setStyleSheet(styleSheet()
                      + QStringLiteral("QTextEdit, QToolButton { color: black; }"
                                       "#qrContent { background: white; border-radius: 6px; }"));

        m_text->setTextInteractionFlags(Qt::NoTextInteraction);
        m_text->setFocusPolicy(Qt::NoFocus);
        m_text->setFrameShape(QFrame::NoFrame);
        m_text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // 换行的宽度由 showContent() 决定。
        m_text->setLineWrapMode(QTextEdit::FixedPixelWidth);
        m_text->viewport()->setAutoFillBackground(false);
        m_text->viewport()->setCursor(Qt::ArrowCursor);
        m_text->document()->setDocumentMargin(0);

        auto *copyAction = new QAction(QIcon(QStringLiteral(":/icons/copy.svg")), QrCodes::tr("复制"), this);
        connect(copyAction, &QAction::triggered, codes, [this, codes] { emit codes->copyRequested(m_content); });
        auto *copy = ui::createPanelButton(this);
        copy->setDefaultAction(copyAction);
        auto *openAction = new QAction(QIcon(QStringLiteral(":/icons/open-link.svg")), QrCodes::tr("打开链接"), this);
        connect(openAction, &QAction::triggered, codes,
                [this, codes] { emit codes->openRequested(webAddress(m_content)); });
        m_open->setDefaultAction(openAction);

        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(2);
        for (QToolButton *button : {copy, m_open}) {
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            buttons->addWidget(button);
        }
        buttons->addStretch();
        auto *content = new QWidget(this);
        content->setObjectName(QStringLiteral("qrContent"));
        auto *text = new QHBoxLayout(content);
        text->setContentsMargins(8, 6, 8, 6);
        text->addWidget(m_text);
        text->addStretch();
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(4, 4, 4, 4);
        layout->setSpacing(4);
        layout->addWidget(content);
        layout->addLayout(buttons);
        hide();
    }

    // 在 marker 下面显示 content，下面放不下时在上面。
    void showContent(const QString &content, const QRect &marker)
    {
        m_content = content;
        m_open->setVisible(!webAddress(content).isEmpty());
        // 先按最大的宽度换行，再收窄到最长的一行，换行的位置不变。
        m_text->setLineWrapColumnOrWidth(kMaxTextWidth);
        m_text->setPlainText(content);
        const int width = qCeil(m_text->document()->idealWidth());
        m_text->setLineWrapColumnOrWidth(width);
        const int height = qCeil(m_text->document()->size().height());
        const int scrollBar = height > kMaxTextHeight ? m_text->verticalScrollBar()->sizeHint().width() : 0;
        m_text->setFixedSize(width + scrollBar, std::min(height, kMaxTextHeight));
        // 正在显示时，隐藏的按钮默认要等到事件循环才不占位置。
        layout()->activate();
        adjustSize();
        // panelPosition() 按右边对齐，这里要和圆点的中间对齐。
        const QRect anchor(marker.center().x() - size().width() / 2, marker.y(), size().width(), marker.height());
        move(panelPosition(size(), anchor, parentWidget()->size()));
        raise();
        show();
    }

protected:
    // 不传给截图窗口，否则会翻看长图。
    void wheelEvent(QWheelEvent *event) override { event->accept(); }

private:
    QString m_content;
    QTextEdit *m_text = nullptr;
    QToolButton *m_open = nullptr;
};

QrCodes::QrCodes(QWidget *overlay)
    : QObject(overlay)
    , m_overlay(overlay)
    , m_card(new Card(this, overlay))
{
    overlay->installEventFilter(this);
}

void QrCodes::find(const QImage &image, const QRect &pixels)
{
    const qint64 key = image.cacheKey();
    if (key == m_imageKey && pixels == m_pixels)
        return;
    m_imageKey = key;
    m_pixels = pixels;
    qDeleteAll(m_markers);
    m_markers.clear();
    const auto showCodes = [this, pixels, search = ++m_searches,
                            scale = image.devicePixelRatio()](const QList<platform::QrCode> &codes) {
        // 识别时换了选区。
        if (search != m_searches)
            return;
        for (const auto &[area, text] : codes) {
            const QPointF center = QRectF(area.translated(pixels.topLeft())).center();
            if (!text.isEmpty())
                m_markers.append(new Marker(text, (center / scale).toPoint(), m_overlay));
        }
        emit found();
    };
    QtConcurrent::run([image, pixels] { return platform::findQrCodes(image.copy(pixels)); }).then(this, showCodes);
}

void QrCodes::place(const QPoint &offset, const QRect &visible)
{
    m_card->hide();
    for (Marker *marker : m_markers) {
        const QPoint center = marker->center() + offset;
        marker->move(center - QPoint(kMarkerSize, kMarkerSize) / 2);
        marker->setVisible(visible.contains(center));
    }
}

bool QrCodes::eventFilter(QObject *, QEvent *event)
{
    if (event->type() == QEvent::Leave) {
        m_card->hide();
    } else if (event->type() == QEvent::MouseMove) {
        // 按住鼠标时是在拖动选区或标注。
        if (const auto *mouse = static_cast<QMouseEvent *>(event); mouse->buttons() == Qt::NoButton)
            pointAt(mouse->position().toPoint());
    }
    return false;
}

void QrCodes::pointAt(const QPoint &pos)
{
    // 从圆点移到面板上，会经过它们之间的空隙。
    if (m_card->isVisible() && m_card->geometry().adjusted(0, -kPanelGap, 0, kPanelGap).contains(pos))
        return;
    const auto marker = std::ranges::find_if(m_markers, [&](const Marker *candidate) {
        return candidate->isVisible() && candidate->geometry().contains(pos);
    });
    // 工具栏可能盖住圆点。
    if (marker == m_markers.end() || m_overlay->childAt(pos))
        m_card->hide();
    else
        m_card->showContent((*marker)->text(), (*marker)->geometry());
}

} // namespace stasis
