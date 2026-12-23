#include "ui/Colors.h"

#include <QColorSpace>
#include <QColorTransform>
#include <QRegularExpression>

#include <algorithm>

namespace stasis::ui {

QColor withOpacity(QColor color, qreal opacity)
{
    color.setAlphaF(opacity);
    return color;
}

std::optional<QColor> parseColor(QStringView text)
{
    const QString input = text.trimmed().toString();

    static const QRegularExpression hex(QStringLiteral("^#?([0-9a-f]{3}|[0-9a-f]{6})$"),
                                        QRegularExpression::CaseInsensitiveOption);
    if (const auto match = hex.match(input); match.hasMatch())
        return QColor::fromString(u'#' + match.captured(1));

    static const QRegularExpression rgb(
        QStringLiteral(R"(^(?:rgb\s*\(\s*)?(\d{1,3})(?:\s*,\s*|\s+)(\d{1,3})(?:\s*,\s*|\s+)(\d{1,3})\s*\)?$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto match = rgb.match(input); match.hasMatch()) {
        const int red = match.captured(1).toInt();
        const int green = match.captured(2).toInt();
        const int blue = match.captured(3).toInt();
        if (std::max({red, green, blue}) <= 255)
            return QColor(red, green, blue);
    }
    return std::nullopt;
}

QGradientStops hueGradientStops()
{
    QGradientStops stops;
    for (int i = 0; i <= 6; ++i)
        stops.append({i / 6.0, QColor::fromHsvF(float(i % 6) / 6, 1, 1)});
    return stops;
}

QColorTransform fromSRgb(const QColorSpace &target)
{
    return QColorSpace(QColorSpace::SRgb).transformationToColorSpace(target);
}

} // namespace stasis::ui
