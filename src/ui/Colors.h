#pragma once

#include <QBrush>
#include <QColor>
#include <QList>
#include <QStringView>

#include <optional>

class QColorSpace;
class QColorTransform;

namespace stasis::ui {

// 主色，用在录制时的边框、出错时的文字这些界面上的红色。标注的红色是 kRed。
inline const QColor kPrimaryColor = QColor::fromRgb(0xd84a2e);
// 荧光笔的默认颜色，和浏览器页内搜索标出结果用的黄色一样。
inline const QColor kHighlighterColor = QColor::fromRgb(0xffff00);

// 强调色，不跟随系统。画在截图画面上时始终用 kAccent；窗口和面板里的控件从 QPalette::Accent 取，
// 浅色外观下是更深的 kLightAccent，上面白色的文字才看得清。
inline constexpr QColor kAccent(0x0A, 0x84, 0xFF);
inline constexpr QColor kLightAccent(0x0B, 0x6B, 0xDE);

// 标注的常用色，画在白底和黑底上都看得清。红色是大多数标注的默认颜色，蓝色是噪点的默认颜色。
inline const QColor kRed = QColor::fromRgb(0xe43c3b);
inline const QColor kBlue = QColor::fromRgb(0x2a76f1);

// 选颜色时列出的常用色，排在工具的默认颜色后面。
inline const QList<QColor> kPresetColors{
    QColor::fromRgb(0xe77412),
    QColor::fromRgb(0x25a351),
    kBlue,
};
inline const QList<QColor> kPresetColorsWithBlackAndWhite =
    kPresetColors + QList<QColor>{QColor::fromRgb(0xffffff), QColor::fromRgb(0x000000)};

// 半透明的 color。用文字的颜色画底色和边框时，浅色和深色外观下都看得清。
QColor withOpacity(QColor color, qreal opacity);

// a 和 b 之间的颜色，part 从 0 到 1，越大越接近 b。
QColor mixed(const QColor &a, const QColor &b, qreal part);

// 表示透明的灰白方格，每格边长 cell。
QBrush checkerboard(int cell);

// 解析用户输入的颜色，不区分大小写，前后空格不限：
// HEX 写成 #d84a2e、d84a2e 或缩写 #d4a；RGB 写成 rgb(216, 74, 46)、216, 74, 46 或 216 74 46。
std::optional<QColor> parseColor(QStringView text);

// 色相渐变的色标：从红色开始，经过黄、绿、青、蓝、品红，回到红色。
QGradientStops hueGradientStops();

// 程序里的颜色值都按 sRGB 理解，和网页、设计稿里的 HEX 一致。截图画面和界面按显示器的色彩空间显示，
// 画颜色之前用这个转换换算到 target，否则在广色域屏幕上颜色会比设定值鲜艳。
QColorTransform fromSRgb(const QColorSpace &target);

} // namespace stasis::ui
