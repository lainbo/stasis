#pragma once

class QImage;
class QRect;

namespace stasis {

class PinnedImage;

// 复制截图，并记住它。之后剪贴板里换成了别的内容，也能把它固定在屏幕上。
// place 是它在屏幕上的位置，全局坐标。从贴图复制时，pin 是那张贴图。
void copyScreenshot(const QImage &image, const QRect &place, PinnedImage *pin = nullptr);

// 这次启动以后有没有复制过截图。
bool hasCopiedScreenshot();

// 把上次复制的截图固定在它原来的位置。它已经固定着时，只移到其他贴图前面。
void pinCopiedScreenshot();

} // namespace stasis
