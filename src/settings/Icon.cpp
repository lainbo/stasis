#include "settings/Icon.h"

#include <QIcon>
#include <QPainter>

namespace stasis::settings {

void drawIcon(QPainter *painter, const QPoint &position, const QIcon &icon, const QColor &color)
{
    QPixmap pixmap = icon.pixmap(kIconSize, painter->device()->devicePixelRatio());
    QPainter tint(&pixmap);
    tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    tint.fillRect(QRect(QPoint(), kIconSize), color);
    tint.end();
    painter->drawPixmap(position, pixmap);
}

} // namespace stasis::settings
