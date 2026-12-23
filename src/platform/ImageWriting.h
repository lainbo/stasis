#pragma once

class QImage;
class QString;

namespace stasis::platform {

// 把 image 写成 AVIF 文件，返回有没有写成。
bool writeAvif(const QImage &image, const QString &path);

} // namespace stasis::platform
