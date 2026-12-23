#pragma once

#include <QList>
#include <QString>

class QImage;

namespace stasis::output {

void copyImage(const QImage &image);

// 截图可以保存成的格式。
struct ImageFormat {
    // 文件的扩展名，也是保存设置时用的名字。
    QString suffix;
    QString name;
    // 在设置里说明它适合什么。
    QString detail;
    // 图片的宽和高最多多少像素。
    int maxSide;
    // 交给 QImageWriter 的画质，-1 是它的默认值。
    int quality;
};

const QList<ImageFormat> &imageFormats();

// 打开保存对话框时先选中哪种格式，用扩展名表示。保存时还可以在对话框里换。
QString defaultImageFormat();
void setDefaultImageFormat(const QString &suffix);

// 弹出保存对话框，按用户选的格式保存图片，返回有没有保存。保存失败时提示原因。
bool saveImageWithDialog(const QImage &image);

} // namespace stasis::output
