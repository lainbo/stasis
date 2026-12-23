#pragma once

#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>

class QImage;
class QUrl;
class QWidget;

namespace stasis {

// 截图窗口里的二维码：正中显示一个圆点，鼠标移上去时显示二维码的内容，可以复制，是网址时还可以打开。
// 圆点不接收鼠标，在上面仍然可以拖动选区、双击复制截图。它自己监听截图窗口的鼠标。
class QrCodes : public QObject {
    Q_OBJECT

public:
    explicit QrCodes(QWidget *overlay);

    // 在后台识别 image 的 pixels 范围里的二维码，单位是图片的像素。和上次相同时不重新识别。
    void find(const QImage &image, const QRect &pixels);
    // 图片的左上角在截图窗口的 offset，只显示正中在 visible 里的二维码，内容面板收起来。
    void place(const QPoint &offset, const QRect &visible);

signals:
    // 识别完了，要用 place() 摆放。
    void found();
    void copyRequested(const QString &text);
    void openRequested(const QUrl &url);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    class Marker;
    class Card;

    // 鼠标移到截图窗口的 pos。
    void pointAt(const QPoint &pos);

    QWidget *m_overlay = nullptr;
    Card *m_card = nullptr;
    QList<Marker *> m_markers;
    // 最近一次识别的图片和范围，以及它是第几次。
    qint64 m_imageKey = 0;
    QRect m_pixels;
    int m_searches = 0;
};

} // namespace stasis
