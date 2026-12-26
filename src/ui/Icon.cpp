#include "ui/Icon.h"

#include "ui/Appearance.h"
#include "ui/Panel.h"

#include <QIconEngine>
#include <QPainter>
#include <QResource>
#include <QSvgRenderer>

namespace stasis::ui {

namespace {

class IconEngine : public QIconEngine {
public:
    explicit IconEngine(const QString &path)
        : m_path(path)
        , m_icon(path)
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        if (!isDark()) {
            m_icon.paint(painter, rect, Qt::AlignCenter, mode, state);
            return;
        }
        // 图标里的白色画在深灰色的底上，底色变浅以后换成面板的颜色。其他颜色不变，比如录屏按钮的红点。
        QByteArray svg = QResource(m_path).uncompressedData();
        svg.replace("#3a3a3c", "#dedee0").replace("#fff", panelColors().background.name().toLatin1());
        // 直接用 QtSvg 画。QImageReader 要靠单独的插件读 SVG，安装包里缺少它时图标是空白的，也不报错。
        QPixmap pixmap(rect.size() * painter->device()->devicePixelRatio());
        pixmap.fill(Qt::transparent);
        QPainter icon(&pixmap);
        QSvgRenderer(svg).render(&icon);
        icon.end();
        // Qt 自带的停用效果在深色的底上几乎看不出来。
        painter->save();
        painter->setOpacity(mode == QIcon::Disabled ? 0.45 : 1);
        painter->drawPixmap(rect, pixmap);
        painter->restore();
    }

    // Qt 自带的不会先清空图片。
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, pixmap.rect(), mode, state);
        return pixmap;
    }

    // 只有往图标里加图片时 Qt 才复制它，这里的图标创建以后不再改。
    QIconEngine *clone() const override { Q_UNREACHABLE_RETURN(nullptr); }

private:
    QString m_path;
    QIcon m_icon;
};

} // namespace

QIcon createIcon(const QString &path)
{
    return QIcon(new IconEngine(path));
}

} // namespace stasis::ui
