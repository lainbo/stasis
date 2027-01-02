#pragma once

#include <QList>
#include <QPointF>
#include <QRgb>
#include <QSizeF>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <utility>

namespace stasis::annotation {

// 颜色的三个分量依次是红、绿、蓝，从 0 到 255，推算的中间结果可以超出。
QVector3D toVector(QRgb color);
// 写在头文件里，逐个像素调用时才能内联。
inline QRgb toRgb(const QVector3D &color)
{
    const auto channel = [](float value) { return std::clamp(qRound(value), 0, 255); };
    return qRgb(channel(color.x()), channel(color.y()), channel(color.z()));
}

// 从方框外面的颜色推算被盖住的背景。方框里面的内容不影响结果。
class Background {
public:
    // 在方框外面 kRing 宽的一圈里取色，单位是逻辑像素。再宽容易取到输入框、按钮外面的颜色。
    static constexpr int kRing = 3;

    // 方框的大小是 size，scale 是一个逻辑像素有几个图片像素。
    // colorAt 返回画面上一点的颜色，坐标从方框的正中算起，不能取色的地方返回空。四周都不能取色时没有结果。
    static std::optional<Background> around(const QSizeF &size, qreal scale,
                                            const std::function<std::optional<QRgb>(const QPointF &)> &colorAt);

    // 坐标从方框的正中算起。
    QVector3D at(const QPointF &pos) const;

private:
    struct Sample {
        QPointF pos;
        QVector3D color;
        float weight;
    };

    // 均匀变化的颜色，纯色和线性渐变都是。
    struct Gradient {
        // 依次是正中的颜色，往右、往下每个逻辑像素的变化。
        std::array<QVector3D, 3> terms;

        static std::array<float, 3> factors(const QPointF &pos) { return {1, float(pos.x()), float(pos.y())}; }

        QVector3D at(const QPointF &pos) const
        {
            const auto [one, x, y] = factors(pos);
            return terms[0] * one + terms[1] * x + terms[2] * y;
        }
    };

    // samples 不能为空。
    Background(const QSizeF &size, QList<Sample> samples);

    static Gradient fitGradient(const QList<Sample> &samples);

    Gradient m_gradient;
    // 方框外面的一圈点，和那里的背景比 m_gradient 多多少。
    QList<std::pair<QPointF, QVector3D>> m_offsets;
};

} // namespace stasis::annotation
