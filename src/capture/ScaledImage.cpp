#include "capture/ScaledImage.h"

#include <QPainter>
#include <QRect>
#include <QTransform>

namespace stasis {

void ScaledImage::paint(QPainter &painter, const QRect &target)
{
    // 按屏幕的物理像素缩放。
    const QSize size = painter.deviceTransform().mapRect(QRectF(target)).size().toSize();
    if (m_scaled.size() != size)
        m_scaled = m_source.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    painter.drawImage(target, m_scaled);
}

} // namespace stasis
