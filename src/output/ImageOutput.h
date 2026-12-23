#pragma once

class QImage;

namespace stasis::output {

void copyImage(const QImage &image);

// 弹出保存对话框，把图片保存成 PNG，返回有没有保存。保存失败时提示原因。
bool saveImageWithDialog(const QImage &image);

} // namespace stasis::output
