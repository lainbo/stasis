#include "capture/Magnifier.h"

#include "capture/PanelLayout.h"
#include "config/Setting.h"

#include <QClipboard>
#include <QColorSpace>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace stasis {

namespace {

const config::Setting<bool> kEnabled("magnifier/enabled");
const config::Setting<bool> kRgb("magnifier/rgb");
const config::Setting<bool> kRelative("magnifier/relativeCoordinates");

// 放大多少个像素，都是单数，鼠标指着的在正中间。
constexpr QSize kPixels(15, 9);
constexpr QPoint kMiddle(kPixels.width() / 2, kPixels.height() / 2);
// 每个像素放大成多大的方格。
constexpr int kCell = 11;
constexpr int kBorder = 2;
constexpr QRect kLens(QPoint(kBorder, kBorder), kPixels *kCell);
// 放大镜和鼠标的距离，不碰到十字指针。
constexpr int kMouseGap = 16;
constexpr int kSwatchSize = 14;
constexpr QColor kGrid(180, 180, 180, 110);
const QColor kCross(kAccent.red(), kAccent.green(), kAccent.blue(), 200);

// 放大镜的左边或上边。优先放在鼠标的右边或下边，超出屏幕时换到另一边。
int placeBeside(int mouse, int length, int screen)
{
    const int after = mouse + kMouseGap;
    return after + length <= screen ? after : mouse - kMouseGap - length;
}

} // namespace

bool Magnifier::isEnabled()
{
    return kEnabled.saved().value_or(true);
}

Magnifier::Magnifier()
    : m_rgb(kRgb.saved().value_or(false))
    , m_relative(kRelative.saved().value_or(false))
{
    setObjectName(QStringLiteral("magnifier"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    // 鼠标移得很快时可能经过放大镜，仍然由截图窗口处理。
    setAttribute(Qt::WA_TransparentForMouseEvents);
    QPalette colors = palette();
    colors.setColor(QPalette::WindowText, Qt::white);
    setPalette(colors);
    QFont textFont = font();
    textFont.setPixelSize(12);
    setFont(textFont);

    m_coordinates = new QLabel;
    m_coordinates->setObjectName(QStringLiteral("coordinates"));
    m_swatch = new QWidget;
    m_swatch->setFixedSize(kSwatchSize, kSwatchSize);
    m_color = new QLabel;
    m_color->setObjectName(QStringLiteral("color"));
    auto *colorRow = new QHBoxLayout;
    colorRow->setSpacing(8);
    colorRow->addWidget(m_swatch);
    colorRow->addWidget(m_color);

    auto *layout = new QVBoxLayout(this);
    constexpr int lensBottom = kLens.y() + kLens.height() + kBorder;
    layout->setContentsMargins(0, lensBottom + 6, 0, 8);
    layout->setSpacing(4);
    layout->addWidget(m_coordinates, 0, Qt::AlignHCenter);
    layout->addLayout(colorRow);
    layout->setAlignment(colorRow, Qt::AlignHCenter);
    m_originHint = new QLabel;
    m_originHint->setObjectName(QStringLiteral("originHint"));
    for (QLabel *hint : {new QLabel(tr("magnifier.format")), new QLabel(tr("magnifier.copy")), m_originHint})
        layout->addWidget(hint, 0, Qt::AlignHCenter);
    setFixedSize(kLens.width() + kBorder * 2, layout->sizeHint().height());
}

void Magnifier::watch(QWidget *overlay, const platform::ScreenFrame &frame)
{
    m_frames.insert(overlay, frame);
    overlay->installEventFilter(this);
    // 正在放大的画面变了，鼠标没有动也要马上更新。
    if (overlay == parentWidget()) {
        showFrame(frame);
        updateText();
    }
}

void Magnifier::setActive(bool active)
{
    m_active = active;
    setVisible(active && parentWidget());
}

void Magnifier::trackMouse(QWidget *receiver, const QPointF &pos)
{
    const platform::ScreenFrame &frame = *m_frames.constFind(receiver);
    const QPointF mouse = pos + platform::placeOnDesktop(frame).topLeft();
    const QPoint pixel(int(std::floor(mouse.x())), int(std::floor(mouse.y())));
    for (const auto &[overlay, other] : m_frames.asKeyValueRange()) {
        const QRect place = platform::placeOnDesktop(other);
        if (platform::canJoin(frame, other) && place.contains(pixel)) {
            pointAt(overlay, mouse - place.topLeft());
            return;
        }
    }
    pointAt(receiver, pos);
}

void Magnifier::pointAt(QWidget *overlay, const QPointF &pos)
{
    if (parentWidget() != overlay) {
        setParent(overlay);
        showFrame(m_frames.value(overlay));
    }
    const QPointF pixel = pos * m_frame.image.devicePixelRatio();
    m_pixel = {std::clamp(int(std::floor(pixel.x())), 0, m_frame.image.width() - 1),
               std::clamp(int(std::floor(pixel.y())), 0, m_frame.image.height() - 1)};
    const QPoint mouse = pos.toPoint();
    move(placeBeside(mouse.x(), width(), overlay->width()), placeBeside(mouse.y(), height(), overlay->height()));
    updateText();
    setVisible(m_active);
}

void Magnifier::showFrame(const platform::ScreenFrame &frame)
{
    m_frame = frame;
    m_toSRgb = m_frame.image.colorSpace().transformationToColorSpace(QColorSpace::SRgb);
}

bool Magnifier::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseMove:
    // 远程控制软件发出的点击可能没有先移动鼠标。
    case QEvent::MouseButtonPress:
        trackMouse(static_cast<QWidget *>(object), static_cast<QMouseEvent *>(event)->position());
        return false;
    // 旧版本里可以把 C 和 P 设成固定、复制等功能的快捷键。放大镜显示着时先给放大镜用，不触发快捷键。
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress: {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool isUsed = usesKey(key);
        m_shiftAlone = isUsed && key->key() == Qt::Key_Shift;
        if (!isVisible() || !isUsed)
            return false;
        event->accept();
        if (event->type() == QEvent::KeyPress && !m_shiftAlone)
            pressKey(key->key());
        return true;
    }
    // Shift 可能是快捷键的一部分，松开时才知道有没有和别的键一起按。
    case QEvent::KeyRelease:
        if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Shift && m_shiftAlone && isVisible())
            pressKey(Qt::Key_Shift);
        return false;
    default:
        return false;
    }
}

bool Magnifier::usesKey(const QKeyEvent *event)
{
    // 按下 Shift 时，事件里已经带有 Shift 修饰键。
    if (event->key() == Qt::Key_Shift)
        return !(event->modifiers() & ~Qt::ShiftModifier);
    return !event->modifiers() && (event->key() == Qt::Key_P || event->key() == Qt::Key_C);
}

void Magnifier::pressKey(int key)
{
    switch (key) {
    case Qt::Key_Shift:
        m_rgb = !m_rgb;
        kRgb.save(m_rgb);
        break;
    case Qt::Key_P:
        m_relative = !m_relative;
        kRelative.save(m_relative);
        break;
    case Qt::Key_C:
        QGuiApplication::clipboard()->setText(m_color->text());
        emit colorCopied();
        return;
    }
    updateText();
}

void Magnifier::updateText()
{
#ifdef Q_OS_WIN
    // 屏幕左上角的位置本来就是像素。
    const QPoint screen = m_frame.geometry.topLeft();
#else
    // 各块屏幕的缩放比例可能不同，全局坐标按鼠标所在屏幕的比例换算成像素。
    const QPoint screen = m_frame.geometry.topLeft() * m_frame.image.devicePixelRatio();
#endif
    const QPoint position = m_relative ? m_pixel : screen + m_pixel;
    m_coordinates->setText(QStringLiteral("(%1, %2)").arg(position.x()).arg(position.y()));
    m_originHint->setText(m_relative ? tr("magnifier.fromMainScreen") : tr("magnifier.fromThisScreen"));
    const QColor color = m_toSRgb.map(m_frame.image.pixelColor(m_pixel));
    m_color->setText(m_rgb ? QStringLiteral("rgb(%1, %2, %3)").arg(color.red()).arg(color.green()).arg(color.blue())
                           : color.name());
    // 字数变了，色块和文字马上移到新的位置。
    layout()->activate();
    update();
}

void Magnifier::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);

    // 超出画面的部分是黑色。
    const QImage pixels = m_frame.image.copy(QRect(m_pixel - kMiddle, kPixels));
    painter.drawImage(kLens, pixels);

    const QRect cell(kLens.topLeft() + kMiddle * kCell, QSize(kCell, kCell));
    painter.save();
    painter.setClipRegion(QRegion(kLens) - cell);
    painter.fillRect(QRect(kLens.x(), cell.y(), kLens.width(), kCell), kCross);
    painter.fillRect(QRect(cell.x(), kLens.y(), kCell, kLens.height()), kCross);
    for (int column = 1; column < kPixels.width(); ++column)
        painter.fillRect(kLens.x() + column * kCell, kLens.y(), 1, kLens.height(), kGrid);
    for (int row = 1; row < kPixels.height(); ++row)
        painter.fillRect(kLens.x(), kLens.y() + row * kCell, kLens.width(), 1, kGrid);
    painter.restore();

    // 边框画在 area 外面。
    const auto drawFrame = [&painter](const QRect &area, int width, const QColor &color) {
        const qreal offset = width / 2.0;
        QPen pen(color, width);
        pen.setJoinStyle(Qt::MiterJoin);
        painter.setPen(pen);
        painter.drawRect(QRectF(area).adjusted(-offset, -offset, offset, offset));
    };
    drawFrame(cell, 3, Qt::black);
    drawFrame(cell, 2, Qt::white);
    drawFrame(kLens, kBorder, Qt::white);

    const QRect swatch = m_swatch->geometry();
    painter.fillRect(swatch, m_frame.image.pixelColor(m_pixel));
    drawFrame(swatch.adjusted(1, 1, -1, -1), 1, Qt::white);
}

} // namespace stasis
