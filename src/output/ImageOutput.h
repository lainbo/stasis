#pragma once

#include <QList>
#include <QString>

class QImage;

namespace stasis::output {

void copyImage(const QImage &image);

// 剪贴板里的图片。复制的是文件时，读取其中第一个图片文件。没有图片时为空。
QImage copiedImage();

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

// 默认保存成哪种格式，用扩展名表示。弹出保存对话框时先选中它，还可以换。
QString defaultImageFormat();
void setDefaultImageFormat(const QString &suffix);

// 保存时要不要直接写进 imageDirectory()，不弹出对话框。
bool savesDirectly();
void setSavesDirectly(bool direct);

// 在截图界面里复制时，要不要也写一份到 imageDirectory()。
bool savesCopies();
void setSavesCopies(bool saves);

// 直接保存到哪个文件夹，默认是系统的“图片”文件夹。
QString imageDirectory();
void setImageDirectory(const QString &directory);

// 保存图片，返回有没有保存。弹出对话框让用户选位置和格式，没能写入时提示原因，让用户另选位置，直到存好或者取消。
// savesDirectly() 时不弹出对话框，在后台写文件，马上返回，没能写入时再像上面那样另选位置。
bool saveImage(const QImage &image);

// 在截图界面里复制了 image。savesCopies() 时在后台保存，没能写入时和上面一样。
void saveCopiedImage(const QImage &image);

// 开始或结束截图。截图界面盖住整个屏幕，后台没能写入的图片等它结束以后再提示。
void setCapturing(bool capturing);

// 后台没能写入，正在提示或者等用户另选位置。这时不能开始截图，截图界面会盖住对话框。
bool isAskingAboutUnsaved();

} // namespace stasis::output
