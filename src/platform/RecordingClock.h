#pragma once

#include <QtGlobal>

#include <algorithm>
#include <iterator>
#include <limits>
#include <vector>

namespace stasis::platform {

// 把系统的时间换算成录屏里的时间：从第一帧画面算起，暂停时停下，继续以后接着往下走。
// 声音送来得晚，收到时可能已经暂停或继续了，所以每一段都要记住。单位由使用的一方决定。
class RecordingClock {
public:
    // 有没有开始过。
    bool isStarted() const { return !m_spans.empty(); }
    bool isRunning() const { return isStarted() && m_spans.back().end == kNever; }

    // 第一次调用时从 0 开始，暂停以后调用就是继续。
    void start(qint64 now) { m_spans.push_back({now, kNever, isStarted() ? at(now) : 0}); }
    void pause(qint64 now) { m_spans.back().end = now; }

    // 系统时间是 time 时录到了哪里。开始之前是负数，暂停期间停在暂停的那一刻。
    qint64 at(qint64 time) const
    {
        const Span &span = spanAt(time);
        return span.position + std::min(time, span.end) - span.start;
    }
    bool isPausedAt(qint64 time) const { return time >= spanAt(time).end; }

private:
    static constexpr qint64 kNever = std::numeric_limits<qint64>::max();

    // 没有暂停的一段。
    struct Span {
        qint64 start;
        qint64 end;
        // 从录屏的什么时间开始。
        qint64 position;
    };

    // time 所在的一段，暂停期间是暂停之前的那一段。
    const Span &spanAt(qint64 time) const
    {
        const auto next = std::ranges::upper_bound(m_spans, time, {}, &Span::start);
        return next == m_spans.begin() ? *next : *std::prev(next);
    }

    std::vector<Span> m_spans;
};

} // namespace stasis::platform
