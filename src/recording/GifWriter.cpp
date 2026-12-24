#include "recording/FrameWriter.h"

#include <QFile>
#include <QHash>
#include <QImage>
#include <QList>
#include <QRect>

#include <algorithm>
#include <array>
#include <vector>

namespace stasis::recording {

namespace {

// 每一帧最多 256 种颜色，留一种表示透明。
constexpr int kMaxColors = 255;
constexpr int kMaxCodeBits = 12;
constexpr int kMaxCodes = 1 << kMaxCodeBits;
// 每一帧最多显示这么久，单位是 1/100 秒。
constexpr qint64 kMaxDelay = 65535;

void appendShort(QByteArray &data, int value)
{
    data.append(char(value & 0xff)).append(char(value >> 8));
}

// GIF 用的 LZW 压缩。indexes 是每个像素的颜色编号，bits 是编号有几位。
QByteArray compress(const std::vector<uchar> &indexes, int bits)
{
    QByteArray packed;
    quint32 pending = 0;
    int pendingBits = 0;
    const auto put = [&](int code, int codeBits) {
        pending |= quint32(code) << pendingBits;
        pendingBits += codeBits;
        while (pendingBits >= 8) {
            packed.append(char(pending & 0xff));
            pending >>= 8;
            pendingBits -= 8;
        }
    };

    const int clearCode = 1 << bits;
    int codeBits = 0;
    int nextCode = 0;
    // 已经编号的序列。键是前一段的编号和后面的一个像素，散列表的大小是编号数的 4 倍，很少冲突。
    struct Entry {
        qint32 key;
        qint16 code;
    };
    std::vector<Entry> table(kMaxCodes * 4);
    const auto reset = [&] {
        std::ranges::fill(table, Entry{-1, 0});
        codeBits = bits + 1;
        nextCode = clearCode + 2;
    };
    // 写下一个编号。解码的一方每收到一个就多一个新编号，新编号写不下时位数增加。
    const auto putCode = [&](int code) {
        put(code, codeBits);
        if (nextCode == 1 << codeBits && codeBits < kMaxCodeBits)
            ++codeBits;
        ++nextCode;
    };
    reset();
    put(clearCode, codeBits);
    int prefix = indexes.front();
    for (auto pixel = indexes.begin() + 1; pixel != indexes.end(); ++pixel) {
        const qint32 key = prefix << 8 | *pixel;
        size_t slot = (quint32(key) * 2654435761u) >> 18;
        while (table[slot].key >= 0 && table[slot].key != key)
            slot = (slot + 1) % table.size();
        if (table[slot].key == key) {
            prefix = table[slot].code;
            continue;
        }
        const int newCode = nextCode;
        putCode(prefix);
        prefix = *pixel;
        if (newCode == kMaxCodes) {
            put(clearCode, codeBits);
            reset();
        } else {
            table[slot] = {key, qint16(newCode)};
        }
    }
    putCode(prefix);
    // 结束标记。
    put(clearCode + 1, codeBits);
    put(0, 7);

    // 分成一块块，每块前面是它的长度，最后是一个空块。
    QByteArray blocks;
    for (qsizetype start = 0; start < packed.size(); start += 255) {
        const QByteArray block = packed.mid(start, 255);
        blocks.append(char(block.size())).append(block);
    }
    return blocks.append('\0');
}

// 相近的颜色，按 6 位的红、绿、蓝归成一组。
struct ColorGroup {
    std::array<qint64, 3> sum{};
    qint64 count = 0;
    int key = 0;

    qreal channel(int index) const { return qreal(sum[size_t(index)]) / qreal(count); }
};

int groupKey(QRgb color)
{
    return (qRed(color) >> 2) << 12 | (qGreen(color) >> 2) << 6 | qBlue(color) >> 2;
}

// 一帧用到的颜色和每个像素的颜色编号。
struct Palette {
    QList<QRgb> colors;
    // 颜色或它的组对应的编号。
    std::vector<uchar> indexOf;
    bool isExact = false;
    QHash<QRgb, uchar> exact;

    uchar index(QRgb color) const { return isExact ? *exact.constFind(color) : indexOf[size_t(groupKey(color))]; }
};

// 颜色太多时，每次把差别最大的一堆分成两半，直到有 kMaxColors 堆，每堆用平均的颜色代替。
Palette reduce(const std::vector<QRgb> &pixels)
{
    std::vector<ColorGroup> all(1 << 18);
    for (const QRgb color : pixels) {
        ColorGroup &group = all[size_t(groupKey(color))];
        group.sum[0] += qRed(color);
        group.sum[1] += qGreen(color);
        group.sum[2] += qBlue(color);
        ++group.count;
    }
    std::vector<ColorGroup> groups;
    for (size_t key = 0; key < all.size(); ++key) {
        if (all[key].count) {
            groups.push_back(all[key]);
            groups.back().key = int(key);
        }
    }

    struct Pile {
        size_t first;
        size_t last;
        int channel = 0;
        qreal mean = 0;
        // 沿差别最大的通道，所有像素和平均值的差的平方和。
        qreal spread = 0;
    };
    const auto createPile = [&](size_t first, size_t last) {
        Pile pile{first, last};
        for (int channel = 0; channel < 3; ++channel) {
            qreal count = 0, sum = 0, squares = 0;
            for (size_t i = first; i < last; ++i) {
                const qreal value = groups[i].channel(channel);
                count += qreal(groups[i].count);
                sum += value * qreal(groups[i].count);
                squares += value * value * qreal(groups[i].count);
            }
            const qreal spread = squares - sum * sum / count;
            if (spread > pile.spread) {
                pile.channel = channel;
                pile.mean = sum / count;
                pile.spread = spread;
            }
        }
        return pile;
    };
    std::vector<Pile> piles{createPile(0, groups.size())};
    while (piles.size() < std::min<size_t>(kMaxColors, groups.size())) {
        const auto widest = std::ranges::max_element(piles, {}, &Pile::spread);
        const Pile pile = *widest;
        const auto begin = groups.begin();
        const auto middle =
            std::partition(begin + qsizetype(pile.first), begin + qsizetype(pile.last),
                           [&](const ColorGroup &group) { return group.channel(pile.channel) <= pile.mean; });
        *widest = createPile(pile.first, size_t(middle - begin));
        piles.push_back(createPile(size_t(middle - begin), pile.last));
    }

    Palette palette;
    palette.indexOf.resize(all.size());
    for (const Pile &pile : piles) {
        std::array<qint64, 3> sum{};
        qint64 count = 0;
        for (size_t i = pile.first; i < pile.last; ++i) {
            for (size_t channel = 0; channel < 3; ++channel)
                sum[channel] += groups[i].sum[channel];
            count += groups[i].count;
            palette.indexOf[size_t(groups[i].key)] = uchar(palette.colors.size());
        }
        palette.colors.append(qRgb(int(sum[0] / count), int(sum[1] / count), int(sum[2] / count)));
    }
    return palette;
}

Palette createPalette(const std::vector<QRgb> &pixels)
{
    // 界面的颜色通常不多，这时颜色完全不变。
    Palette palette{.isExact = true};
    QRgb last = ~pixels.front();
    for (const QRgb color : pixels) {
        if (color == last || palette.exact.contains(color))
            continue;
        if (palette.colors.size() == kMaxColors)
            return reduce(pixels);
        palette.exact.insert(color, uchar(palette.colors.size()));
        palette.colors.append(color);
        last = color;
    }
    return palette;
}

class GifWriter : public FrameWriter {
public:
    GifWriter(const QString &path, const QSize &size)
        : m_file(path)
    {
        QByteArray header("GIF89a");
        appendShort(header, size.width());
        appendShort(header, size.height());
        // 没有全局的颜色表，每一帧用自己的。
        header.append(3, '\0');
        // 一直循环播放。
        header.append("\x21\xff\x0bNETSCAPE2.0\x03\x01").append(3, '\0');
        m_isComplete = m_file.open(QFile::WriteOnly);
        write(header);
    }

    void addFrame(const QImage &frame, qint64 time) override
    {
        m_end = time;
        const QRect changed = m_last.isNull() ? frame.rect() : changedArea(frame);
        if (changed.isEmpty())
            return;
        writePending(time);
        m_pending = encode(frame, changed);
        m_pendingTime = time;
        m_last = frame.copy();
    }

    void addSound(const QByteArray &, qint64) override { Q_UNREACHABLE(); }

    bool finish() override
    {
        // 播放完停一下再从头开始，看得出在哪里结束。
        writePending(m_end + 1000);
        write(";");
        m_file.close();
        return m_isComplete;
    }

private:
    void write(const QByteArray &data) { m_isComplete = m_file.write(data) == data.size() && m_isComplete; }

    // 和上一帧相比变了的范围。
    QRect changedArea(const QImage &frame) const
    {
        QRect area;
        for (int y = 0; y < frame.height(); ++y) {
            const auto *now = reinterpret_cast<const QRgb *>(frame.constScanLine(y));
            const auto *before = reinterpret_cast<const QRgb *>(m_last.constScanLine(y));
            const auto *end = now + frame.width();
            const auto *first = std::mismatch(now, end, before).first;
            if (first == end)
                continue;
            const auto *last = end - 1;
            while (*last == before[last - now])
                --last;
            area |= QRect(QPoint(int(first - now), y), QPoint(int(last - now), y));
        }
        return area;
    }

    // 一帧要等下一帧到了才知道显示多久，所以先留着。
    void writePending(qint64 until)
    {
        if (m_pending.isEmpty())
            return;
        // 按总的时间取整，每一帧的误差不会累积。
        const qint64 delay = std::min((until + 5) / 10 - (m_pendingTime + 5) / 10, kMaxDelay);
        QByteArray control("\x21\xf9\x04");
        // 保留上一帧，后面写明透明色是哪个编号。
        control.append(char(1 << 2 | 1));
        appendShort(control, int(delay));
        control.append(char(m_transparent)).append('\0');
        write(control + m_pending);
    }

    QByteArray encode(const QImage &frame, const QRect &area)
    {
        std::vector<QRgb> pixels;
        std::vector<uchar> same;
        same.reserve(size_t(area.width()) * size_t(area.height()));
        for (int y = area.top(); y <= area.bottom(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(frame.constScanLine(y));
            const auto *before = m_last.isNull() ? nullptr : reinterpret_cast<const QRgb *>(m_last.constScanLine(y));
            for (int x = area.left(); x <= area.right(); ++x) {
                same.push_back(before && before[x] == line[x]);
                if (!same.back())
                    pixels.push_back(line[x]);
            }
        }

        const Palette palette = createPalette(pixels);
        // 没变的像素写成透明的，露出上一帧的内容，压缩得更小。
        m_transparent = int(palette.colors.size());
        std::vector<uchar> indexes;
        indexes.reserve(same.size());
        auto color = pixels.cbegin();
        for (const uchar isTransparent : same)
            indexes.push_back(isTransparent ? uchar(m_transparent) : palette.index(*color++));

        // 颜色表的长度是 2 的整数次方，至少 4 种。
        int bits = 2;
        while (1 << bits <= m_transparent)
            ++bits;
        QByteArray data(",");
        for (const int value : {area.x(), area.y(), area.width(), area.height()})
            appendShort(data, value);
        data.append(char(0x80 | (bits - 1)));
        for (const QRgb used : palette.colors)
            data.append(char(qRed(used))).append(char(qGreen(used))).append(char(qBlue(used)));
        data.append(((qsizetype(1) << bits) - palette.colors.size()) * 3, '\0');
        return data.append(char(bits)).append(compress(indexes, bits));
    }

    QFile m_file;
    bool m_isComplete = false;
    QImage m_last;
    // 已经编码、还没有写进文件的一帧，它从什么时候开始显示，透明色是哪个编号。
    QByteArray m_pending;
    qint64 m_pendingTime = 0;
    int m_transparent = 0;
    qint64 m_end = 0;
};

} // namespace

std::unique_ptr<FrameWriter> createGifWriter(const QString &path, const QSize &size)
{
    return std::make_unique<GifWriter>(path, size);
}

} // namespace stasis::recording
