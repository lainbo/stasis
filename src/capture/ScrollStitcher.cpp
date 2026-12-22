#include "capture/ScrollStitcher.h"

#include <QColorSpace>
#include <QHash>
#include <QPainter>
#include <QRectF>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <numeric>
#include <utility>

namespace stasis {

namespace {

// 网页两边固定的侧栏不跟着滚动，分成几格比较，只要有一部分内容移动就能认出来。
constexpr int kColumns = 16;
constexpr int kTileRows = 512;
// 找移动的距离时，新画面里每隔几行取一行去旧画面里找。
constexpr int kSampleStep = 4;
// 得票最多的几个距离再逐行核对。
constexpr int kCandidates = 8;
// 至少有这么多格对得上才算移动过，少了可能是巧合。
constexpr int kMinMatches = 32;

// 向下取整的除法，长图往上变长时行号是负数。
int tileOf(int row)
{
    return row >= 0 ? row / kTileRows : -((-row - 1) / kTileRows) - 1;
}

} // namespace

ScrollStitcher::Prints ScrollStitcher::fingerprint(const QImage &frame) const
{
    Prints prints(rows() * kColumns);
    size_t *print = prints.data();
    const int width = frame.width();
    for (int y = m_top; y < m_bottom; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(frame.constScanLine(y));
        for (int column = 0; column < kColumns; ++column, ++print) {
            const int left = width * column / kColumns;
            const int count = width * (column + 1) / kColumns - left;
            const QRgb *cell = line + left;
            // 和错开一个像素的自己相同，就是只有一种颜色。
            const bool plain = count < 2 || std::memcmp(cell, cell + 1, (count - 1) * sizeof(QRgb)) == 0;
            *print = plain ? 0 : qHashBits(cell, count * sizeof(QRgb), column);
        }
    }
    return prints;
}

bool ScrollStitcher::add(const QImage &frame)
{
    Prints prints = fingerprint(frame);
    if (isEmpty()) {
        m_start = m_top;
        m_end = m_bottom;
        paste(frame, m_top, m_bottom);
    } else if (const auto shift = findShift(prints)) {
        m_offset += *shift;
        // 除了新露出来的，再重贴半个选区：盖掉上一帧里固定在边上的底栏和悬浮按钮。
        // 不贴另外半个，那边可能有固定的导航栏。
        const int middle = (m_top + m_bottom) / 2;
        if (m_offset + m_bottom > m_end) {
            paste(frame, std::min(m_end - m_offset, middle), m_bottom);
            m_end = m_offset + m_bottom;
        } else if (m_offset + m_top < m_start) {
            paste(frame, m_top, std::max(m_start - m_offset, middle));
            m_start = m_offset + m_top;
        }
    } else if (isStill(prints)) {
        // 图片滚到以后才加载出来，换掉先截到的空白。
        for (int row = 0; row < rows(); ++row) {
            const auto line = row * kColumns;
            if (!std::equal(&prints[line], &prints[line] + kColumns, &std::as_const(m_prints)[line]))
                paste(frame, m_top + row, m_top + row + 1);
        }
    } else {
        return false;
    }
    m_last = frame;
    m_prints = std::move(prints);
    return true;
}

std::optional<int> ScrollStitcher::findShift(const Prints &next) const
{
    const Prints &last = m_prints;
    // 没有变的格子可能是固定的侧栏，也可能根本没有滚动，都不能说明移动了多少。
    QHash<size_t, int> samples;
    samples.reserve(rows() / kSampleStep * kColumns);
    for (int row = 0; row < rows(); row += kSampleStep) {
        for (int i = row * kColumns; i < (row + 1) * kColumns; ++i) {
            if (next[i] != 0 && next[i] != last[i])
                samples.tryEmplace(next[i], row);
        }
    }
    if (samples.isEmpty())
        return std::nullopt;

    // 每找到一处同样的内容，就给它移动的距离投一票。下标是距离加 rows()。
    QList<int> votes(2 * rows());
    for (int i = 0; i < last.size(); ++i) {
        if (last[i] == 0)
            continue;
        if (const auto sample = samples.constFind(last[i]); sample != samples.cend())
            ++votes[i / kColumns - *sample + rows()];
    }
    QList<int> candidates(votes.size());
    std::iota(candidates.begin(), candidates.end(), 0);
    const auto end = candidates.begin() + std::min<qsizetype>(kCandidates, candidates.size());
    std::ranges::partial_sort(candidates, end, std::greater(), [&](int index) { return votes[index]; });
    candidates.erase(end, candidates.end());

    std::optional<int> best;
    // 移动 shift 以后对得上的比例。至少要有四分之一对得上，否则只是页面里有一小块东西在动。
    double bestRatio = 0.25;
    for (const int index : std::as_const(candidates)) {
        const int shift = index - rows();
        int matched = 0;
        int compared = 0;
        const int lastCell = (rows() - std::max(shift, 0)) * kColumns;
        for (int i = std::max(-shift, 0) * kColumns; i < lastCell; ++i) {
            // 移动前后、原地不动都一样的内容，比如表格的竖线，说明不了什么。
            const bool moved = next[i] == last[i + shift * kColumns];
            if (next[i] == 0 || (moved && next[i] == last[i]))
                continue;
            matched += moved;
            ++compared;
        }
        if (matched >= kMinMatches && matched > bestRatio * compared) {
            best = shift;
            bestRatio = double(matched) / compared;
        }
    }
    return best;
}

bool ScrollStitcher::isStill(const Prints &next) const
{
    int visible = 0;
    int changed = 0;
    for (int i = 0; i < next.size(); ++i) {
        if (m_prints[i] == 0)
            continue;
        ++visible;
        changed += next[i] != m_prints[i];
    }
    return changed * 2 <= visible;
}

void ScrollStitcher::setTop(int top)
{
    const int old = std::exchange(m_top, top);
    if (isEmpty())
        return;
    paste(m_last, top, old);
    m_start = m_offset + top;
    m_prints = fingerprint(m_last);
}

void ScrollStitcher::setBottom(int bottom)
{
    const int old = std::exchange(m_bottom, bottom);
    if (isEmpty())
        return;
    paste(m_last, old, bottom);
    m_end = m_offset + bottom;
    m_prints = fingerprint(m_last);
}

void ScrollStitcher::paste(const QImage &frame, int from, int to)
{
    for (int row = from; row < to;) {
        const int target = m_offset + row;
        const int index = tileOf(target);
        const int first = target - index * kTileRows;
        const int count = std::min(to - row, kTileRows - first);
        Tile &tile = m_tiles[index];
        if (tile.pixels.isNull()) {
            tile.pixels = QImage(frame.width(), kTileRows, frame.format());
            tile.pixels.fill(Qt::white);
        }
        std::memcpy(tile.pixels.scanLine(first), frame.constScanLine(row), size_t(count) * frame.bytesPerLine());
        tile.thumbnail = {};
        row += count;
    }
}

QImage ScrollStitcher::image() const
{
    QImage image(size(), m_last.format());
    image.setDevicePixelRatio(m_last.devicePixelRatio());
    image.setColorSpace(m_last.colorSpace());
    for (int row = m_start; row < m_end;) {
        const int index = tileOf(row);
        const int first = row - index * kTileRows;
        const int count = std::min(m_end - row, kTileRows - first);
        std::memcpy(image.scanLine(row - m_start), m_tiles.at(index).pixels.constScanLine(first),
                    size_t(count) * image.bytesPerLine());
        row += count;
    }
    return image;
}

QImage ScrollStitcher::thumbnail(int width, qreal from, int length) const
{
    const qreal scale = qreal(width) / m_last.width();
    QImage image(width, length, m_last.format());
    image.fill(Qt::white);
    image.setColorSpace(m_last.colorSpace());
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const qreal origin = m_start + from / scale;
    for (int index = tileOf(int(origin)); index <= tileOf(m_end - 1); ++index) {
        const QRectF target(0, (index * kTileRows - origin) * scale, width, kTileRows * scale);
        if (target.top() >= length)
            break;
        const Tile &tile = m_tiles.at(index);
        if (tile.thumbnail.width() != width)
            tile.thumbnail =
                tile.pixels.scaled(target.size().toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        painter.drawImage(target, tile.thumbnail);
    }
    return image;
}

} // namespace stasis
