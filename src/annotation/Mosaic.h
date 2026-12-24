#pragma once

#include "annotation/ShapeAnnotation.h"

#include <QBrush>
#include <QCache>
#include <QHash>
#include <QImage>
#include <QRandomGenerator>

#include <memory>
#include <utility>

namespace stasis::annotation {

// 同一块屏幕上的矩形和笔迹共用纹理。纹理固定在画布上，画笔只决定露出哪一部分。
// 贴图翻转、旋转或缩放后换成新的，已有的马赛克继续用原来的，颜色不变。
class MosaicTextures {
public:
    // Style::variant 的取值。Pixels 的颜色来自截图，知道字体和排版时仍可能比对出原文，盖住敏感内容要用 Noise。
    enum Variant { Pixels = 0, Noise = 1 };

    explicit MosaicTextures(const QImage &source);
    void setSelection(const QRect &selection);
    // 换成另一张截图，方格重新取色。
    void setSource(const QImage &source);
    // 截图里只有 changed 这一块变了，单位是逻辑像素。受它影响的方格重新取色，其余的不变。
    void updateSource(const QImage &source, const QRect &changed);
    QBrush brush(const Style &style, const QColorTransform &toTarget) const;

private:
    struct BlockGrid {
        // 每个方格存一个像素，透明表示还没有取过色。取过的不再变，拖动时画面才稳定。
        QImage tiles;
        QRect visible;
    };

    QBrush pixelBlocks(int size) const;

    QImage m_source;
    QRect m_selection;
    // 种子每次截图都不同。固定种子时，别人可以用同样的程序对候选文字打码，再逐一比对。
    mutable QRandomGenerator m_random = QRandomGenerator::securelySeeded();
    mutable QHash<int, BlockGrid> m_blocks;
    mutable QCache<QRgb, QBrush> m_noise{8};
};

class MosaicRectangle : public RectangleAnnotation {
public:
    MosaicRectangle(const Style &style, const QPointF &start, std::shared_ptr<const MosaicTextures> textures)
        : RectangleAnnotation(style, start)
        , m_textures(std::move(textures))
    {
    }

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<MosaicRectangle>(*this); }
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;

protected:
    QPainterPath area() const override { return outerArea(); }

private:
    std::shared_ptr<const MosaicTextures> m_textures;
};

// 一次按下到松开是一笔。保留路径和当时的样式，不参与选中和编辑。
class MosaicStroke : public Paintable {
public:
    MosaicStroke(const Style &style, const QPointF &start, std::shared_ptr<const MosaicTextures> textures)
        : m_style(style)
        , m_parts{{QPainterPath(start), {}}}
        , m_textures(std::move(textures))
    {
    }

    QRectF append(const QPointF &pos);
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;
    void translate(const QPointF &offset) override;

private:
    // 长笔迹分段缓存轮廓，鼠标移动只需重算末段。每段从上一段的终点开始。
    struct Part {
        QPainterPath path;
        mutable QPainterPath area;
    };
    QPainterPath outline(const QPainterPath &path) const;

    Style m_style;
    QList<Part> m_parts;
    std::shared_ptr<const MosaicTextures> m_textures;
};

} // namespace stasis::annotation
