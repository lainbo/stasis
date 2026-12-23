#include "capture/TargetPicker.h"

#include <algorithm>

namespace stasis {

namespace {

// 两次查询至少隔这么久，单位是毫秒。浏览器马上回答大概的元素，再让网页计算准确的。元素极多的网页算得慢，
// 鼠标每移动一下就问，没算完的会越积越多，截图结束以后网页还要忙很久。
constexpr int kFindInterval = 50;
// 网页第一次只回答大概的元素，同时在后台计算准确的，要再问一次才能得到；刚打开辅助功能的程序也要过一会才有元素。
// 鼠标停着不动时，隔这么久再问，之后每次间隔加倍，超过上限就不再问。单位是毫秒。
constexpr int kFirstRetry = 100;
constexpr int kLastRetry = 1600;
// 识别出的范围稳定这么久，预览框才移过去，单位是毫秒。
constexpr int kSettleTime = 80;
// 预览框移到新范围用的时间，单位是毫秒。
constexpr int kMotionTime = 140;

} // namespace

TargetPicker::TargetPicker(const QList<QRect> &screens, QObject *parent)
    : QObject(parent)
    , m_screens(screens)
    , m_finder(platform::createElementFinder())
{
    m_findTimer.setSingleShot(true);
    connect(&m_findTimer, &QTimer::timeout, this, &TargetPicker::findElements);
    m_settle.setObjectName(QStringLiteral("settle"));
    m_settle.setSingleShot(true);
    m_settle.setInterval(kSettleTime);
    connect(&m_settle, &QTimer::timeout, this, &TargetPicker::moveToTarget);
    m_motion.setDuration(kMotionTime);
    // 一开始就走得快，跟得上鼠标，到达时慢下来。
    m_motion.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_shown = value.toRect();
        emit previewChanged();
    });
}

void TargetPicker::setWindows(const QList<platform::ScreenWindow> &windows)
{
    clear();
    m_windows = windows;
    for (const QRect &screen : m_screens)
        m_windows.append({screen});
}

void TargetPicker::setEnabled(bool enabled)
{
    m_enabled = enabled;
    if (!enabled)
        clear();
}

void TargetPicker::pointAt(const QPoint &pos)
{
    if (!m_enabled || m_pos == pos)
        return;
    m_pos = pos;
    m_retryDelay = kFirstRetry;
    const auto window =
        std::ranges::find_if(m_windows, [&](const auto &candidate) { return candidate.geometry.contains(pos); });
    if (const auto index = window - m_windows.begin(); index != m_window || m_levels.isEmpty()) {
        m_window = index;
        setLevels({m_windows[index].geometry}, 0);
    }
    findElements();
}

void TargetPicker::freeze()
{
    // 程序还没回答鼠标现在的位置时，去掉已经不在鼠标下面的元素。
    if (m_pos && !target().contains(*m_pos)) {
        m_levels.removeIf([this](const QRect &level) { return !level.contains(*m_pos); });
        m_level = 0;
    }
    m_pos.reset();
    m_findTimer.stop();
    showTarget();
}

void TargetPicker::clear()
{
    freeze();
    setLevels({}, 0);
}

void TargetPicker::changeLevel(int steps)
{
    setLevels(m_levels, std::clamp<qsizetype>(m_level + steps, 0, m_levels.size() - 1));
    moveToTarget();
}

void TargetPicker::toggleElements()
{
    m_findsElements = !m_findsElements;
    setLevels({m_levels.last()}, 0);
    moveToTarget();
    findElements();
}

void TargetPicker::findElements()
{
    if (!m_pos || !m_findsElements || m_finding || m_windows[m_window].processId == 0)
        return;
    if (!m_nextFind.hasExpired()) {
        m_findTimer.start(int(m_nextFind.remainingTime()));
        return;
    }
    m_findTimer.stop();
    m_nextFind.setRemainingTime(kFindInterval);
    m_finding = true;
    m_finder->find(m_windows[m_window], *m_pos, [this, window = m_window, pos = *m_pos](const QList<QRect> &elements) {
        m_finding = false;
        if (!m_pos)
            return;
        // 鼠标还在最里层的元素里时，回答仍然有用。
        const bool stillInside = m_pos == pos || (!elements.isEmpty() && elements.first().contains(*m_pos));
        if (m_findsElements && window == m_window && stillInside)
            takeElements(elements);
        if (m_pos != pos) {
            findElements();
        } else if (m_retryDelay <= kLastRetry) {
            m_findTimer.start(m_retryDelay);
            m_retryDelay *= 2;
        }
    });
}

void TargetPicker::takeElements(const QList<QRect> &elements)
{
    const QRect window = m_windows[m_window].geometry;
    QList<QRect> levels;
    for (const QRect &element : elements + QList<QRect>{window}) {
        const QRect visible = element & window;
        if (visible.contains(*m_pos)
            && (levels.isEmpty() || (visible != levels.last() && visible.contains(levels.last()))))
            levels.append(visible);
    }
    // 用滚轮扩大过，新的位置也在这个范围里，就保持不变，免得点击之前手一抖又缩回去。
    const qsizetype kept = m_level > 0 ? levels.indexOf(target()) : 0;
    setLevels(levels, std::max<qsizetype>(kept, 0));
}

void TargetPicker::setLevels(const QList<QRect> &levels, qsizetype level)
{
    const QRect before = target();
    m_levels = levels;
    m_level = level;
    if (target() == before)
        return;
    if (before.isEmpty() || target().isEmpty())
        showTarget();
    else
        m_settle.start();
}

void TargetPicker::moveToTarget()
{
    m_settle.stop();
    if (target() == m_framed)
        return;
    m_framed = target();
    m_motion.stop();
    m_motion.setStartValue(m_shown);
    m_motion.setEndValue(m_framed);
    m_motion.start();
    // 尺寸标签马上换成新的范围。
    emit previewChanged();
}

void TargetPicker::showTarget()
{
    m_settle.stop();
    m_motion.stop();
    m_framed = target();
    m_shown = m_framed;
    emit previewChanged();
}

} // namespace stasis
