#pragma once

#include "annotation/Background.h"
#include "annotation/ShapeAnnotation.h"

#include <QBrush>
#include <QCache>
#include <QHash>
#include <QImage>
#include <QList>
#include <QRandomGenerator>
#include <QRegion>

#include <memory>
#include <optional>
#include <random>
#include <utility>

namespace stasis::annotation {

// 画布上的一张画面，position 是它的左上角在画布上的位置。
struct Picture {
    QImage image;
    QPoint position = {};
};

// 同一张画布上的矩形和笔迹共用纹理。纹理固定在画布上，画笔只决定露出哪一部分。
// 贴图翻转、旋转或缩放后换成新的，已有的马赛克继续用原来的，颜色不变。
class MosaicTextures {
public:
    // Style::variant 的取值。用户设置里存的就是这些数字，已有的不能改。
    // Pixels 盖住认出来的文字时用随机的颜色，其余的颜色来自截图。文字没认出来时，知道字体和排版仍可能比对出原文，
    // 盖住敏感内容要用 Noise 或 Barcode。
    // Barcode 的条纹跟着矩形走，由 MosaicRectangle 自己画，没有笔迹。
    enum Variant { Pixels = 0, Noise = 1, Barcode = 2 };

    // pictures 互不重叠，中间可以有空白。
    explicit MosaicTextures(const QList<Picture> &pictures);
    void setSelection(const QRect &selection);
    // 换成另外的画面，方格重新取色。
    void setPictures(const QList<Picture> &pictures);
    // 画面里只有 changed 这些地方变了。受它们影响的方格重新取色，其余的不变。
    void updatePictures(const QList<Picture> &pictures, const QRegion &changed);
    // Pixels 和 Noise 的纹理。
    QBrush brush(const Style &style, const QColorTransform &toTarget) const;
    // 画布上 pos 处的颜色，选区外面和没有画面的地方为空。
    std::optional<QRgb> colorAt(const QPointF &pos) const;
    // area 里的文字识别过没有。
    bool isRead(const QRect &area) const { return QRegion(area).subtracted(m_read).isEmpty(); }
    // area 里的画面，每块屏幕一张。
    QList<Picture> picturesIn(const QRect &area) const;
    // area 里的文字识别过了，lines 是每一行的范围。盖住它们的方格换成随机的颜色，area 已经识别过时不变。
    void setText(const QRect &area, const QList<QRect> &lines);
    // 纹理里一个逻辑像素画成几个像素。
    qreal scale() const;
    // 换过几次画面。
    int version() const { return m_version; }

private:
    struct BlockGrid {
        // 每个方格存一个像素，透明表示还没有取过色。取过的不再变，拖动时画面才稳定。
        QImage tiles;
        // tiles 是哪些方格。
        QRect extent;
        QRect visible;
    };
    // 画面里的一行文字。整行只留下背景和笔画两种颜色，看不出笔画在哪里。
    struct TextLine {
        TextLine(const Picture &picture, const QRect &area);

        QRect area;
        // 坐标从 area 的正中算起。
        Background background;
        QVector3D ink;
    };

    QBrush pixelBlocks(int size) const;
    // changed 里的画面变了，受影响的方格重新取色。
    void clearBlocks(const QRegion &changed);
    // 画布上的 block 是方格露出来的部分。没有文字的地方用 sample 里 count 个像素的平均色，有文字的地方用随机的颜色。
    QRgb blockColor(const QRect &block, const QRect &sample, int count, std::minstd_rand &random) const;

    QList<Picture> m_pictures;
    int m_version = 0;
    QRect m_selection;
    // 识别过文字的范围。
    QRegion m_read;
    QList<TextLine> m_lines;
    // m_lines 占的全部范围。
    QRegion m_text;
    // 种子每次截图都不同。固定种子时，别人可以用同样的程序对候选文字打码，再逐一比对。
    size_t m_seed = size_t(QRandomGenerator::securelySeeded().generate64());
    mutable QHash<int, BlockGrid> m_blocks;
    // 按颜色和缩放比例保存。
    mutable QCache<std::pair<QRgb, qreal>, QBrush> m_noise{8};
};

// 用 MosaicTextures 画的内容。
class Mosaic {
public:
    virtual ~Mosaic() = default;
    // 用像素马赛克盖住的范围，是其他样式时为空。坐标和 textures() 的一样。
    virtual QRect pixelArea() const = 0;
    const std::shared_ptr<MosaicTextures> &textures() const { return m_textures; }

protected:
    explicit Mosaic(std::shared_ptr<MosaicTextures> textures)
        : m_textures(std::move(textures))
    {
    }

    std::shared_ptr<MosaicTextures> m_textures;
};

class MosaicRectangle : public RectangleAnnotation, public Mosaic {
public:
    MosaicRectangle(const Style &style, const QPointF &start, std::shared_ptr<MosaicTextures> textures)
        : RectangleAnnotation(style, start)
        , Mosaic(std::move(textures))
    {
    }

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<MosaicRectangle>(*this); }
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;
    QRect pixelArea() const override;

protected:
    QPainterPath area() const override { return outerArea(); }
    qreal maxCornerRadius() const override;

private:
    struct BarcodeImage {
        QRectF box;
        QTransform toCanvas;
        qreal scale = 0;
        int version = 0;
        QImage image;
    };

    QBrush barcodeBrush() const;

    // 每个条形码的条纹都不同，移动和改大小时不变。
    quint32 m_seed = QRandomGenerator::global()->generate();
    // 矩形和画面都没变时一直用同一张。选区变了也不重新取色，拖动时画面才稳定。
    mutable BarcodeImage m_barcode;
};

// 一次按下到松开是一笔。保留路径和当时的样式，不参与选中和编辑。
class MosaicStroke : public Paintable, public Mosaic {
public:
    MosaicStroke(const Style &style, const QPointF &start, std::shared_ptr<MosaicTextures> textures)
        : Mosaic(std::move(textures))
        , m_style(style)
        , m_parts{{QPainterPath(start), {}}}
    {
    }

    QRectF append(const QPointF &pos);
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;
    void translate(const QPointF &offset) override;
    QRect pixelArea() const override;

private:
    // 长笔迹分段缓存轮廓，鼠标移动只需重算末段。每段从上一段的终点开始。
    struct Part {
        QPainterPath path;
        mutable QPainterPath area;
    };
    const QPainterPath &outline(const Part &part) const;

    Style m_style;
    QList<Part> m_parts;
};

} // namespace stasis::annotation
