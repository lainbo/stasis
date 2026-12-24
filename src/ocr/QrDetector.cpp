#include "ocr/QrDetector.h"

#include <QImage>
#include <QPolygonF>

#include <ReadBarcode.h>

namespace stasis::ocr {

QList<QrCode> findQrCodes(const QImage &image)
{
    const QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
    const ZXing::ImageView view(gray.constBits(), gray.width(), gray.height(), ZXing::ImageFormat::Lum,
                                int(gray.bytesPerLine()));
    // 默认会改写一些特殊格式的内容，这里要原文。
    const auto options = ZXing::ReaderOptions().formats(ZXing::BarcodeFormat::QRCode).textMode(ZXing::TextMode::Plain);
    QList<QrCode> codes;
    for (const ZXing::Barcode &code : ZXing::ReadBarcodes(view, options)) {
        QPolygonF corners;
        for (const ZXing::PointI &corner : code.position())
            corners.append(QPointF(corner.x, corner.y));
        const bool isText = code.contentType() != ZXing::ContentType::Binary;
        codes.append({corners.boundingRect().toRect(), isText ? QString::fromStdString(code.text()) : QString()});
    }
    return codes;
}

} // namespace stasis::ocr
