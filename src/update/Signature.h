#pragma once

class QByteArray;

namespace stasis::update {

// signature 是不是作者用自己的私钥给 content 签的名（ML-DSA-65）。
bool isSignedByAuthor(const QByteArray &content, const QByteArray &signature);

} // namespace stasis::update
