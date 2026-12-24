#pragma once

#include <QImage>
#include <QSize>

#include <EbSvtAv1Enc.h>

#include <vector>

namespace stasis::platform {

// AV1 编码器要的 YUV 4:2:0 画面，宽和高都是双数。亮度每个像素一个值，颜色每 2×2 个像素一个值。
// 用 BT.709 的系数，亮度从 16 到 235。
class YuvFrame {
public:
    explicit YuvFrame(const QSize &size)
        : m_width(size.width())
        , m_height(size.height())
        , m_luma(size_t(m_width) * size_t(m_height))
        , m_blue(m_luma.size() / 4)
        , m_red(m_luma.size() / 4)
        , m_format{
              .luma = m_luma.data(),
              .cb = m_blue.data(),
              .cr = m_red.data(),
              .y_stride = uint32_t(m_width),
              .cr_stride = uint32_t(m_width / 2),
              .cb_stride = uint32_t(m_width / 2),
          }
    {
    }

    // 告诉编码器画面的颜色是怎样表示的，原来的画面是 sRGB。
    static void describeColors(EbSvtAv1EncConfiguration &config)
    {
        config.color_primaries = EB_CICP_CP_BT_709;
        config.transfer_characteristics = EB_CICP_TC_SRGB;
        config.matrix_coefficients = EB_CICP_MC_BT_709;
        config.color_range = EB_CR_STUDIO_RANGE;
    }

    EbSvtIOFormat *format() { return &m_format; }
    uint32_t byteCount() const { return uint32_t(m_luma.size() * 3 / 2); }

    void fill(const QImage &image)
    {
        for (int y = 0; y < m_height; ++y) {
            const uchar *line = image.constScanLine(y);
            uint8_t *luma = m_luma.data() + size_t(y) * size_t(m_width);
            for (int x = 0; x < m_width; ++x) {
                const uchar *pixel = line + x * 4;
                luma[x] = uint8_t((11966 * pixel[2] + 40254 * pixel[1] + 4064 * pixel[0] + 1081344) >> 16);
            }
        }
        for (int y = 0; y < m_height / 2; ++y) {
            const uchar *upper = image.constScanLine(y * 2);
            const uchar *lower = image.constScanLine(y * 2 + 1);
            uint8_t *blue = m_blue.data() + size_t(y) * size_t(m_width / 2);
            uint8_t *red = m_red.data() + size_t(y) * size_t(m_width / 2);
            for (int x = 0; x < m_width / 2; ++x) {
                const int left = x * 8;
                const int b = upper[left] + upper[left + 4] + lower[left] + lower[left + 4];
                const int g = upper[left + 1] + upper[left + 5] + lower[left + 1] + lower[left + 5];
                const int r = upper[left + 2] + upper[left + 6] + lower[left + 2] + lower[left + 6];
                blue[x] = uint8_t((-6596 * r - 22189 * g + 28784 * b + 33685504) >> 18);
                red[x] = uint8_t((28784 * r - 26145 * g - 2639 * b + 33685504) >> 18);
            }
        }
    }

private:
    int m_width;
    int m_height;
    std::vector<uint8_t> m_luma;
    std::vector<uint8_t> m_blue;
    std::vector<uint8_t> m_red;
    EbSvtIOFormat m_format;
};

} // namespace stasis::platform
