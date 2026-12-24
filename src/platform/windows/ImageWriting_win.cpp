#include "platform/ImageWriting.h"

#include "platform/YuvFrame.h"

#include <QFile>
#include <QPainter>

// 系统的 Windows Imaging Component 写不了 AVIF，装了 AV1 扩展也会报告找不到编码器，所以自己编码和写文件头。

namespace stasis::platform {

namespace {

// 数字越小越清楚，文件也越大。和 Mac 版写出来的一样清楚。
constexpr uint32_t kQuality = 20;
// 数字越小压缩得越好，编码越慢。5K 全屏的截图约 1 秒。
constexpr int8_t kSpeed = 6;

// 编码成一帧 AV1，内存不够时返回空的。
QByteArray encoded(const QImage &image)
{
    const QSize odd(image.width() % 2, image.height() % 2);
    QImage even(image.size() + odd, QImage::Format_RGB32);
    QPainter painter(&even);
    // 宽或高是单数时，最后一列或一行画两遍，补成双数。
    painter.drawImage(QRect(QPoint(odd.width(), odd.height()), image.size()), image);
    painter.drawImage(QRect(QPoint(), image.size()), image);
    painter.end();
    YuvFrame frame(even.size());
    frame.fill(even);

    EbComponentType *handle = nullptr;
    EbSvtAv1EncConfiguration config;
    if (svt_av1_enc_init_handle(&handle, &config) != EB_ErrorNone)
        return {};
    config.source_width = uint32_t(image.width());
    config.source_height = uint32_t(image.height());
    config.encoder_bit_depth = 8;
    config.enc_mode = kSpeed;
    config.qp = kQuality;
    config.avif = true;
    config.pred_structure = ALL_INTRA;
    YuvFrame::describeColors(config);
    QByteArray data;
    if (svt_av1_enc_set_parameter(handle, &config) == EB_ErrorNone && svt_av1_enc_init(handle) == EB_ErrorNone) {
        EbBufferHeaderType input{};
        input.size = sizeof(input);
        input.p_buffer = reinterpret_cast<uint8_t *>(frame.format());
        input.n_filled_len = frame.byteCount();
        input.pic_type = EB_AV1_KEY_PICTURE;
        svt_av1_enc_send_picture(handle, &input);
        EbBufferHeaderType end{};
        end.size = sizeof(end);
        end.flags = EB_BUFFERFLAG_EOS;
        svt_av1_enc_send_picture(handle, &end);
        EbBufferHeaderType *output = nullptr;
        svt_av1_enc_get_packet(handle, &output, 1);
        // 开头两个字节是分隔标记，AVIF 里不能有。
        data = QByteArray(reinterpret_cast<const char *>(output->p_buffer), output->n_filled_len).sliced(2);
        svt_av1_enc_release_out_buffer(&output);
        svt_av1_enc_deinit(handle);
    }
    svt_av1_enc_deinit_handle(handle);
    return data;
}

// 高位在前，占 bytes 个字节。
QByteArray number(qsizetype value, int bytes)
{
    QByteArray result;
    for (int shift = (bytes - 1) * 8; shift >= 0; shift -= 8)
        result.append(char(value >> shift));
    return result;
}

// AVIF 文件由一个个盒子组成，每个开头是大小和类型。
QByteArray box(const char *type, const QByteArray &content)
{
    return number(content.size() + 8, 4) + type + content;
}

// 有些盒子的内容前面还有版本号。
QByteArray versionedBox(const char *type, const QByteArray &content, int version = 0)
{
    return box(type, number(version, 1) + number(0, 3) + content);
}

// 说明图片的大小、颜色和编码，图片本身从文件的第 offset 个字节开始。
QByteArray metadata(const QByteArray &data, const QSize &size, qsizetype offset)
{
    // 序列头的前两个字节是类型和长度，再过 5 位是 5 位的级别。
    const int level = (uchar(data[2]) & 7) << 2 | uchar(data[3]) >> 6;
    const QByteArray properties = versionedBox("ispe", number(size.width(), 4) + number(size.height(), 4))
        // 三个颜色通道，都是 8 位。
        + versionedBox("pixi", number(0x03080808, 4))
        // 0x0c 表示 8 位、4:2:0。
        + box("av1C", number(0x81, 1) + number(level, 1) + number(0x0c, 1) + number(0, 1))
        // 和 YuvFrame::describeColors() 说明的一样。
        + box("colr",
              "nclx" + number(EB_CICP_CP_BT_709, 2) + number(EB_CICP_TC_SRGB, 2) + number(EB_CICP_MC_BT_709, 2)
                  + number(0, 1));
    const QByteArray id = number(1, 2);
    const QByteArray one = number(1, 2);
    return versionedBox(
        "meta",
        versionedBox("hdlr", number(0, 4) + "pict" + QByteArray(13, '\0'))
            + versionedBox("pitm", id)
            // 位置和长度各占 4 个字节，只有一段。
            + versionedBox(
                "iloc", number(0x4400, 2) + one + id + number(0, 2) + one + number(offset, 4) + number(data.size(), 4))
            + versionedBox("iinf", one + versionedBox("infe", id + number(0, 2) + "av01" + number(0, 1), 2))
            // 图片用到上面四个属性，其中 av1C 是解码必需的，加上 0x80。
            + box("iprp",
                  box("ipco", properties)
                      + versionedBox("ipma", number(1, 4) + id + number(4, 1) + number(0x01028304, 4))));
}

} // namespace

bool writeAvif(const QImage &image, const QString &path)
{
    const QByteArray data = encoded(image);
    if (data.isEmpty())
        return false;
    const QByteArray type = box("ftyp", "avif" + number(0, 4) + "avif" + "mif1" + "miaf");
    // 说明的长度和里面写的位置无关，先算出长度才知道图片从哪里开始。
    const qsizetype offset = type.size() + metadata(data, image.size(), 0).size() + 8;
    const QByteArray content = type + metadata(data, image.size(), offset) + box("mdat", data);
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.flush();
}

} // namespace stasis::platform
