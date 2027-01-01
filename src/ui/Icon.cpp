#include "ui/Icon.h"

#include "ui/Appearance.h"
#include "ui/Panel.h"

#include <QIconEngine>
#include <QPainter>
#include <QRegularExpression>
#include <QResource>
#include <QSvgRenderer>

#include <optional>

namespace stasis::ui {

namespace {

// 浅色的线条在深色的底上看起来比实际粗，线宽乘上这个数以后和浅色外观下看起来一样粗。
constexpr qreal kBrightStrokeScale = 0.88;

struct IconColors {
    QColor line;
    QColor inside;
};

class IconEngine : public QIconEngine {
public:
    explicit IconEngine(const QString &path, const std::optional<IconColors> &colors = {})
        : m_path(path)
        , m_icon(path)
        , m_colors(colors)
    {
    }

    QString iconName() override { return m_path; }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        if (!m_colors && !isDark()) {
            m_icon.paint(painter, rect, Qt::AlignCenter, mode, state);
            return;
        }
        // 图标里的白色画在深灰色的底上，底色变浅以后换成面板的颜色。其他颜色不变，比如录屏按钮的红点。
        const auto [line, inside] = m_colors.value_or(IconColors{panelIconColor(), panelColors().background});
        QString svg = QString::fromUtf8(QResource(m_path).uncompressedData());
        svg.replace(QLatin1StringView("#fff"), inside.name()).replace(QLatin1StringView("#3a3a3c"), line.name());
        if (line.lightness() > 127) {
            static const QRegularExpression strokeWidth(QStringLiteral("stroke-width=\"([0-9.]+)\""));
            for (auto match = strokeWidth.match(svg); match.hasMatch();) {
                const QString thinner = QString::number(match.captured(1).toDouble() * kBrightStrokeScale);
                svg.replace(match.capturedStart(1), match.capturedLength(1), thinner);
                match = strokeWidth.match(svg, match.capturedStart(1) + thinner.size());
            }
        }
        // 直接用 QtSvg 画。QImageReader 要靠单独的插件读 SVG，安装包里缺少它时图标是空白的，也不报错。
        QPixmap pixmap(rect.size() * painter->device()->devicePixelRatio());
        pixmap.fill(Qt::transparent);
        QPainter icon(&pixmap);
        QSvgRenderer(svg.toUtf8()).render(&icon);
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
    // 不为空时始终用这两种颜色画，否则跟着外观变。
    std::optional<IconColors> m_colors;
};

} // namespace

QIcon createIcon(const QString &path)
{
    return QIcon(new IconEngine(path));
}

QIcon recolored(const QIcon &icon, const QColor &line, const QColor &inside)
{
    // 没有图标的按钮只显示文字。
    return icon.isNull() ? icon : QIcon(new IconEngine(icon.name(), IconColors{line, inside}));
}

} // namespace stasis::ui
