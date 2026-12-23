#include "ui/Icon.h"

#include "ui/Appearance.h"
#include "ui/Panel.h"

#include <QApplication>
#include <QBuffer>
#include <QIconEngine>
#include <QImageReader>
#include <QPainter>
#include <QResource>
#include <QStyle>
#include <QStyleOption>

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
        QBuffer buffer(&svg);
        QImageReader reader(&buffer, "svg");
        reader.setScaledSize(rect.size() * painter->device()->devicePixelRatio());
        QStyleOption option;
        option.palette = QGuiApplication::palette();
        painter->drawPixmap(
            rect, QApplication::style()->generatedIconPixmap(mode, QPixmap::fromImageReader(&reader), &option));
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
