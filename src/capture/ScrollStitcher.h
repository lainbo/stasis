#pragma once

#include <QImage>
#include <QList>
#include <QSize>

#include <map>
#include <optional>

namespace stasis {

// 把页面滚动时连续截到的画面拼成一张长图。只处理竖向滚动，横向的画面由调用方先转 90°。
// 画面比选区长，选区是其中的 [top, bottom) 行，拖动选区的两端时才能露出旁边的内容。
//
// 每帧都要在一次屏幕刷新的时间里算完，所以比较的是每行像素的指纹，不逐个比较像素。
class ScrollStitcher {
public:
    ScrollStitcher(int top, int bottom)
        : m_top(top)
        , m_bottom(bottom)
    {
    }

    // 还没有收到画面。
    bool isEmpty() const { return m_last.isNull(); }
    // 加上一帧。和上一帧对不上时返回 false，长图不变，之后的画面能对上时继续。
    bool add(const QImage &frame);
    // 改变选区的一端，长图的这一端跟着变，停在选区边上。
    void setTop(int top);
    void setBottom(int bottom);

    // 长图的宽和长。
    QSize size() const { return {m_last.width(), m_end - m_start}; }
    // 长图的起点相对第一帧画面第一行的位置，以及上一帧画面滚动了多远。往回滚过第一帧时是负数。
    int start() const { return m_start; }
    int offset() const { return m_offset; }
    // 选区现在框住的内容从长图的哪一行开始。
    int viewStart() const { return m_offset + m_top - m_start; }

    QImage image() const;
    // 长图从 from 开始的一段，缩小成宽 width 的图片，长 length，单位都是缩小后的像素。
    // 缩小的结果会留着，下次只重算变过的部分。
    QImage thumbnail(int width, qreal from, int length) const;

private:
    // 每行分成几格，每格一个指纹。整格只有一种颜色时是 0：空白处到处都一样，不能用来找位置。
    using Prints = QList<size_t>;

    // 长图按固定的行数分块存放，变长时不用搬动已有的部分。
    struct Tile {
        QImage pixels;
        mutable QImage thumbnail;
    };

    Prints fingerprint(const QImage &frame) const;
    int rows() const { return m_bottom - m_top; }
    // 从上一帧到 next，内容向上移动了多少行。看不出移动时为空。
    std::optional<int> findShift(const Prints &next) const;
    // 页面是不是没有滚动，只是其中一小部分变了。
    bool isStill(const Prints &next) const;
    // 把 frame 的 [from, to) 行放到长图上。
    void paste(const QImage &frame, int from, int to);

    int m_top = 0;
    int m_bottom = 0;
    int m_offset = 0;
    // 长图的两端，和 m_offset 一样从第一帧画面的第一行算起。
    int m_start = 0;
    int m_end = 0;
    QImage m_last;
    Prints m_prints;
    std::map<int, Tile> m_tiles;
};

} // namespace stasis
