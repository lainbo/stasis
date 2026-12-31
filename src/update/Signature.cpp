#include "update/Signature.h"

#include <QByteArray>
#include <QFile>

#include <mldsa_native.h>

#include <cstdint>

namespace stasis::update {

namespace {

const uint8_t *bytes(const QByteArray &data)
{
    return reinterpret_cast<const uint8_t *>(data.constData());
}

// PEM 文件去掉首尾两行是 base64，解码后前面是算法的编号，剩下的是公钥。
QByteArray readPublicKey()
{
    QFile file(QStringLiteral(":/update-key.pub"));
    [[maybe_unused]] const bool isOpen = file.open(QIODevice::ReadOnly);
    Q_ASSERT(isOpen);
    const QByteArray pem = file.readAll();
    const qsizetype begin = pem.indexOf('\n');
    const qsizetype end = pem.indexOf("-----END");
    return QByteArray::fromBase64(pem.sliced(begin, end - begin)).last(MLDSA65_PUBLICKEYBYTES);
}

} // namespace

bool isSignedByAuthor(const QByteArray &content, const QByteArray &signature)
{
    // 库里的函数不知道签名有多长，总是读这么多。
    return signature.size() == MLDSA65_BYTES
        && mldsa65_verify(bytes(signature), bytes(content), size_t(content.size()), nullptr, 0, bytes(readPublicKey()))
        == 0;
}

} // namespace stasis::update
