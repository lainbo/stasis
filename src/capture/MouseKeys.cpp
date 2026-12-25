#include "capture/MouseKeys.h"

#include "capture/Shortcuts.h"
#include "platform/Windowing.h"

#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScreen>

#include <algorithm>
#include <array>

namespace stasis {

namespace {

constexpr auto kEnabledProperty = "stasisMouseKeys";
// 按住多久以后开始连续移动，和之后每隔多久移动 1 像素，单位是毫秒。
constexpr int kHoldDelay = 250;
constexpr int kStepInterval = 8;

// key 移动鼠标的方向，其他键为空。
QPoint directionOf(int key)
{
    switch (key) {
    case Qt::Key_W:
    case Qt::Key_Up:
        return {0, -1};
    case Qt::Key_A:
    case Qt::Key_Left:
        return {-1, 0};
    case Qt::Key_S:
    case Qt::Key_Down:
        return {0, 1};
    case Qt::Key_D:
    case Qt::Key_Right:
        return {1, 0};
    default:
        return {};
    }
}

bool isTyping()
{
    const QWidget *focus = QApplication::focusWidget();
    return focus && focus->testAttribute(Qt::WA_InputMethodEnabled);
}

// 屏幕的右边和下边多算 1 像素，框选时才能选到最后一列和最后一行。
bool isOnScreen(const QPoint &pos)
{
    return std::ranges::any_of(QGuiApplication::screens(), [&](const QScreen *screen) {
        return screen->geometry().adjusted(0, 0, 1, 1).contains(pos);
    });
}

} // namespace

void MouseKeys::enableIn(QWidget *window)
{
    // 按键和鼠标可能在不同的窗口上，所以全部窗口共用一个，监听整个程序的事件。
    static const QPointer<MouseKeys> shared = new MouseKeys(qApp);
    window->setProperty(kEnabledProperty, true);
}

bool MouseKeys::movesMouse(QKeyCombination keys)
{
    return !(keys.keyboardModifiers() & ~Qt::ShiftModifier) && !directionOf(keys.key()).isNull();
}

MouseKeys::MouseKeys(QObject *parent)
    : QObject(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &MouseKeys::repeat);
    qApp->installEventFilter(this);
}

bool MouseKeys::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
        if (object->isWindowType())
            m_pressed = static_cast<QWindow *>(object);
        return false;
    case QEvent::ShortcutOverride:
        if (!object->isWidgetType() || !static_cast<QWidget *>(object)->window()->property(kEnabledProperty).toBool()
            || !blocksShortcut(static_cast<QKeyEvent *>(event)))
            return false;
        event->accept();
        return true;
    case QEvent::KeyPress:
        return object->isWidgetType() && press(static_cast<QWidget *>(object), static_cast<QKeyEvent *>(event));
    case QEvent::KeyRelease:
        if (const auto *key = static_cast<QKeyEvent *>(event); !key->isAutoRepeat())
            release(key->key());
        return false;
    default:
        return false;
    }
}

bool MouseKeys::blocksShortcut(const QKeyEvent *event)
{
    if (QGuiApplication::mouseButtons() == Qt::NoButton)
        return false;
    // 拖动途中不能换工具或开始长截图，按字母还可能是在移动鼠标或取色。复制、保存、撤销和重做不影响拖动。
    const int key = event->key();
    return (key < Qt::Key_Escape || isFunctionKey(key))
        && std::ranges::none_of(
               std::array{QKeySequence::Copy, QKeySequence::Save, QKeySequence::Undo, QKeySequence::Redo},
               [event](auto standard) { return event->matches(standard); });
}

bool MouseKeys::press(QWidget *receiver, const QKeyEvent *event)
{
    // macOS 上方向键总是带有 KeypadModifier。
    if (event->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier)) {
        // 按着 ⌘ 时，系统不通知其他键已经松开。
        stop();
        return false;
    }
    const QPoint direction = directionOf(event->key());
    if (direction.isNull() || !receiver->window()->property(kEnabledProperty).toBool())
        return false;
    // 按住鼠标时总是移动鼠标。没有按住时先交给正在接收按键的控件，比如滑杆，它不用的才会传到窗口。
    if (QGuiApplication::mouseButtons() == Qt::NoButton && (!receiver->isWindow() || isTyping()))
        return false;
    if (event->isAutoRepeat() || m_held.contains(event->key()))
        return true;
    m_window = receiver->window();
    m_held.append(event->key());
    if (!m_timer.isActive())
        m_timer.start(kHoldDelay);
    move(direction);
    return true;
}

void MouseKeys::release(int key)
{
    m_held.removeOne(key);
    if (m_held.isEmpty())
        m_timer.stop();
}

void MouseKeys::stop()
{
    m_held.clear();
    m_timer.stop();
}

void MouseKeys::repeat()
{
    // 窗口关闭或者不再接收按键时，收不到松开的通知。鼠标移到另一块屏幕时，换成那里的窗口接收按键。
    const QWidget *active = QApplication::activeWindow();
    if (!m_window || !active || !active->property(kEnabledProperty).toBool()) {
        stop();
        return;
    }
    m_timer.setInterval(kStepInterval);
    QPoint offset;
    for (const int key : m_held)
        offset += directionOf(key);
    // W 和 ↑ 同时按住时仍然每次移动 1 像素。
    move({std::clamp(offset.x(), -1, 1), std::clamp(offset.y(), -1, 1)});
}

void MouseKeys::move(const QPoint &offset)
{
    const QPoint before = QCursor::pos();
    QPoint pos = before;
    // 横竖分开判断，走斜线碰到屏幕边缘时沿着边缘走。
    for (const QPoint &step : {QPoint(offset.x(), 0), QPoint(0, offset.y())}) {
        if (isOnScreen(pos + step))
            pos += step;
    }
    if (pos == before)
        return;
    platform::moveCursor(pos);
    // 系统移动指针时不通知窗口。
    const Qt::MouseButtons buttons = QGuiApplication::mouseButtons();
    QWindow *window = buttons ? m_pressed.data() : QGuiApplication::topLevelAt(pos);
    if (!window)
        return;
    QMouseEvent event(QEvent::MouseMove, window->mapFromGlobal(QPointF(pos)), pos, pos, Qt::NoButton, buttons,
                      QGuiApplication::keyboardModifiers(), Qt::MouseEventSynthesizedByApplication);
    QCoreApplication::sendEvent(window, &event);
}

} // namespace stasis
