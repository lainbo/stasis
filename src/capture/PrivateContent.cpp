#include "capture/PrivateContent.h"

#include "ocr/QrDetector.h"
#include "ocr/TextRecognizer.h"
#include "platform/ContentDetection.h"

#include <QBitArray>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QString>

#include <algorithm>

namespace stasis {

namespace {

// 识别出的位置有误差，文字左右和上下各多盖高度的几分之一，才不会露出笔画。
constexpr int kSideMarginRatio = 3;
constexpr int kVerticalMarginRatio = 12;
// 二维码的四周多盖边长的几分之一。
constexpr int kCodeMarginRatio = 30;

// 按格式就能认出来的信息。有捕获组时只盖住捕获组。文字来自图片识别，字母 O 可能被认成数字 0。
const QList<QRegularExpression> &patterns()
{
    static const QList<QRegularExpression> patterns{
        // 邮箱。
        QRegularExpression(QStringLiteral(R"((?i)[a-z0-9._%+\-]+@[a-z0-9.\-]+\.[a-z]{2,})")),
        // 手机号。
        QRegularExpression(QStringLiteral(R"((?<!\d)(?:\+?86[- ]?)?1[3-9]\d[- ]?\d{4}[- ]?\d{4}(?!\d))")),
        // 身份证号：地区、出生日期、顺序码和校验位。
        QRegularExpression(QStringLiteral(
            R"((?<!\d)[1-9]\d{5}(?:19|20)\d{2}(?:0[1-9]|1[0-2])(?:0[1-9]|[12]\d|3[01])\d{3}[\dXx](?!\w))")),
        // 车牌号，新能源的多一位。至少有一个数字，“新iPhone”这样的不算。
        QRegularExpression(QStringLiteral(
            R"([京津沪渝冀豫云辽黑湘皖鲁新苏浙赣鄂桂甘晋蒙陕吉闽贵粤青藏川宁琼][A-Z][·• .]?(?=[A-Z]*\d)[A-Z0-9]{5,6}(?!\w))")),
        // IP 地址，本机的除外。
        QRegularExpression(QStringLiteral(
            R"((?<![\d.])(?!127\.|0\.)(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)(?![\d.]))")),
        // 常见服务的访问密钥，以及 JWT。
        QRegularExpression(QStringLiteral(
            R"((?<!\w)(?:sk-(?=[\w\-]*\d)[\w\-]{16,}|gh[pousr]_\w{20,}|github_pat_\w{20,}|AKIA[0-9A-Z]{16}|eyJ[\w\-]{10,}\.[\w\-.]+))")),
        // 写在名称后面的密码。没有数字的多半是代码里的类型，后面跟着一对括号的是函数调用。
        QRegularExpression(QStringLiteral(
            R"((?i)(?:passw[o0]rd|passwd|secret|t[o0]ken|api[_\-]?key)["']?\s*[:=：]\s*(?=[!-~]*\d)(?![\w.]+\(.*\))([!-~]{4,}))")),
        QRegularExpression(QStringLiteral(R"((?:密码|口令)\s*[:：]\s*([!-~]{4,}))")),
    };
    return patterns;
}

// 银行卡号的最后一位是校验位，可以和其他一长串数字区分开。
bool isCardNumber(const QString &text)
{
    int sum = 0;
    bool doubled = false;
    for (auto character = text.crbegin(); character != text.crend(); ++character) {
        if (!character->isDigit())
            continue;
        const int value = character->digitValue() * (doubled ? 2 : 1);
        sum += value / 10 + value % 10;
        doubled = !doubled;
    }
    return sum % 10 == 0;
}

// text 里每个字符要不要盖住。几条规则认出的范围可能重叠。
QBitArray secretCharacters(const QString &text, const QList<QRegularExpression> &ownPatterns)
{
    QBitArray secret(text.size());
    for (const QRegularExpression &pattern : patterns() + ownPatterns) {
        for (const QRegularExpressionMatch &match : pattern.globalMatch(text)) {
            const int last = match.lastCapturedIndex();
            for (int group = std::min(1, last); group <= last; ++group)
                secret.fill(true, match.capturedStart(group), match.capturedEnd(group));
        }
    }
    static const QRegularExpression card(
        QStringLiteral(R"((?<!\d)[2-6]\d{3}(?:[ \-]?\d{4}){3}(?:[ \-]?\d{1,3})?(?!\d))"));
    for (const QRegularExpressionMatch &match : card.globalMatch(text)) {
        if (isCardNumber(match.captured()))
            secret.fill(true, match.capturedStart(), match.capturedEnd());
    }
    for (const auto &[from, length] : platform::findContacts(text))
        secret.fill(true, from, from + length);
    return secret;
}

QRect withMargin(const QRect &text)
{
    const int side = text.height() / kSideMarginRatio;
    const int vertical = text.height() / kVerticalMarginRatio + 1;
    return text.adjusted(-side, -vertical, side, vertical);
}

// 照片里的图案也可能被认成文字：只有一个字时把握可能超过九成，两个字以上时很少超过八成半。真的文字很少低于这些数。
bool isCertain(const ocr::Segment &segment)
{
    return segment.confidence > (segment.text.size() > 1 ? 0.85F : 0.95F);
}

// 其他程序里复制的图片可能背景透明，上面多数是深色的文字，垫上白色才认得出来。
QImage onWhite(const QImage &image)
{
    if (!image.hasAlphaChannel())
        return image;
    QImage opaque(image.size(), QImage::Format_RGB32);
    opaque.setDevicePixelRatio(image.devicePixelRatio());
    opaque.fill(Qt::white);
    QPainter(&opaque).drawImage(QPoint(), image);
    return opaque;
}

} // namespace

PrivateContent findPrivateContent(const QImage &image, const QList<QRegularExpression> &ownPatterns)
{
    const QImage opaque = onWhite(image);
    PrivateContent content;
    for (const ocr::Segment &segment : ocr::recognizeSegments(opaque)) {
        content.lines.append(withMargin(segment.box));
        const QBitArray secret = secretCharacters(segment.text, ownPatterns);
        if (isCertain(segment) || secret.count(true) > 0)
            content.certainLines.append(withMargin(segment.box));
        for (qsizetype from = 0, to = 0; from < secret.size(); from = to) {
            to = from + 1;
            while (to < secret.size() && secret[to] == secret[from])
                ++to;
            if (secret[from])
                content.secrets.append(withMargin(segment.rangeBox(from, to)));
        }
    }
    for (const auto &[area, text] : ocr::findQrCodes(opaque)) {
        const int margin = area.width() / kCodeMarginRatio + 1;
        content.secrets.append(area.adjusted(-margin, -margin, margin, margin));
    }
    return content;
}

QList<QRect> findTextLines(const QImage &image)
try {
    QList<QRect> lines;
    for (const ocr::Segment &segment : ocr::recognizeSegments(onWhite(image))) {
        if (isCertain(segment))
            lines.append(withMargin(segment.box));
    }
    return lines;
} catch (const std::exception &) {
    return {};
}

} // namespace stasis
