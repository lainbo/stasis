#pragma once

#include <QImage>
#include <QList>
#include <QMutex>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>

namespace stasis::recording {

enum class ClickEffect {
    None,
    // 一圈圈散开的水波纹。
    Ripple,
    // 屏幕向里陷下去，再弹回来。
    Dent,
};

// 画在录屏画面上的效果，标出鼠标点了哪里，显示按了哪些键。
// 点击和按键在主线程发生，画面在后台线程处理。
class FrameEffects {
public:
    // area 是录制的范围，size 是画面的大小，见 FrameArea。
    FrameEffects(ClickEffect clickEffect, const QRectF &area, const QSize &size);

    // 从下一帧画面开始播放点击 pos 的效果，pos 和 area 用同一个坐标系。
    void addClick(const QPointF &pos);
    // 从下一帧画面开始，在左下角显示一会儿 text。
    void addKey(const QString &text);
    // 画在 time 毫秒时的画面上。
    void paint(QImage &frame, qint64 time);

private:
    struct Click {
        QPointF pos;
        // 开始播放的时间，还没有画过时是 -1。
        qint64 start = -1;
    };
    struct Key {
        QImage cap;
        qint64 start = -1;
    };

    void paintKeys(QImage &frame, qint64 time) const;

    ClickEffect m_clickEffect;
    QPointF m_origin;
    // 一个逻辑像素对应画面的几个像素。
    qreal m_scale;
    // 按键的文字、间距按这个比例放大。画面越大，字也越大。
    qreal m_keyScale;
    QMutex m_mutex;
    QList<Click> m_clicks;
    QList<Key> m_keys;
};

} // namespace stasis::recording
