#pragma once

#include <QSize>
#include <QWidget>

class QLabel;

namespace stasis {

class ScrollStitcher;

// 长截图的缩略图，下面写着长图现在的尺寸。长图太长时只显示选区附近的一段，不会缩成一条细线。
// 鼠标在缩略图上点击或拖动时，请求翻到对应的位置。
class ScrollPreview : public QWidget {
    Q_OBJECT

public:
    explicit ScrollPreview(QWidget *parent = nullptr);

    // 显示 image 拼好的长图，之后它每次变化都要再调用一次。竖向滚动时 direction 是 Qt::Vertical。
    // viewStart 是看到的部分从长图的哪里开始，viewLength 是看到多长，单位是物理像素。
    // 大小随内容改变，不超过 available，由调用方重新摆放。
    void showImage(const ScrollStitcher &image, Qt::Orientation direction, int viewStart, int viewLength,
                   const QSize &available);
    // 至少要有这么大的地方才放得下。
    static QSize minimumSpace();
    // 在尺寸下面显示一条提示，为空时不显示。
    void setMessage(const QString &message);

signals:
    // ratio 从 0 到 1，是长图里能翻到的最前面到最后面。
    void viewRequested(qreal ratio);

private:
    class Thumbnail;

    Thumbnail *m_thumbnail = nullptr;
    QLabel *m_size = nullptr;
    QLabel *m_message = nullptr;
};

} // namespace stasis
