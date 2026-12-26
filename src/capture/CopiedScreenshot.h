#pragma once

class QImage;
class QRect;

namespace stasis {

class PinnedImage;

// 复制截图，并记住它。之后剪贴板里换成了文字，也能把它固定在屏幕上。
// place 是它在屏幕上的位置，全局坐标。从贴图复制时，pin 是那张贴图。
void copyScreenshot(const QImage &image, const QRect &place, PinnedImage *pin = nullptr);

// 固定复制的图片，返回有没有。剪贴板里是其他程序复制的图片时，以鼠标为中心显示它，否则把上次复制的截图放在它原来的位置。
// 图片已经固定着时，只移到其他贴图前面。
bool pinCopiedImage();

} // namespace stasis
