#include "platform/ContentDetection.h"

#include <QRegularExpression>

namespace stasis::platform {

namespace {

// Windows 没有像 NSDataDetector 那样的接口，按常见的写法找。手机号由 PrivateContent.cpp 找，两个平台共用。

QList<QRegularExpression> phonePatterns()
{
    // 文字识别可能把短横线认成长一点的。
    const QString dash = QStringLiteral("[-‐–—－]");
    const QString gap = QStringLiteral("[-‐–—－ ]");
    // 前后连着别的数字的不算，比如小数、时间和 IP 地址。
    const QString start = QStringLiteral(R"((?<![\w.])(?<!\d[-‐–—－:]))");
    // 分机号，或者写在后面的另一个号码。
    const QString extension = QStringLiteral(R"((?: ?(?:转|轉|分机|分機|ext\.?|[#/]|%1) ?\d{1,8})?)").arg(dash);
    const QString end = QStringLiteral(R"((?!\w|[-‐–—－.:]\d))");
    const auto pattern = [&](const QString &number) {
        return QRegularExpression(start + number + extension + end, QRegularExpression::CaseInsensitiveOption);
    };
    return {
        // 带国家或地区代码的，一共 8 到 15 位数字。
        pattern(QStringLiteral(R"((?:\+|00(?=86)|(?=86%2))[1-9](?:%1?[(（]?\d[)）]?){7,14})").arg(gap, dash)),
        // 区号和号码分开写的座机。四位一段、前面还有一段的是卡号。
        pattern(QStringLiteral(
                    R"((?!(?<=\b\d{4} )\d{4} \d{4} )(?:[(（]0[1-9]\d{0,2}[)）]|0[1-9]\d{0,2}%1) ?\d{3,4}%1?\d{3,4})")
                    .arg(gap)),
        // 连着写的国内座机。
        pattern(QStringLiteral(R"(0(?:10|2\d|[3-9]\d{2})[2-9]\d{6,7})")),
        // 400 和 800 开头的客服电话。
        pattern(QStringLiteral(R"([48]00(?:%1?\d){7})").arg(gap)),
        // 美国和加拿大的电话。
        pattern(QStringLiteral(R"((?:[(（][2-9]\d{2}[)）] ?|[2-9]\d{2}%1)[2-9]\d{2}%1\d{4})").arg(dash)),
        // 没有区号的，前面写明是电话才算。
        pattern(
            QStringLiteral(
                R"((?:电话|電話|座机|座機|热线|熱線|传真|傳真|tel|phone|fax)(?:号码|號碼)?\.? ?[:：]? ?\K\d(?:%1?\d){6,11})")
                .arg(gap)),
    };
}

QList<QRegularExpression> addressPatterns()
{
    // 地名里的一个字。这些字几乎不出现在地名里，碰到时地址从后面开始。
    const QString character = QStringLiteral(R"((?:(?![的了是在到住寄送去这這那个個很请請])[\x{4e00}-\x{9fff}]))");
    // 找到一级就不再试别的断法，否则一长串“区”要试很久。
    const QString region =
        QStringLiteral(
            R"((?>(?:%1{2,8}?(?:自治区|自治區|特别行政区|特別行政區|自治州|街道|[省市])|%1{1,8}?[区區县縣旗镇鎮乡鄉]) ?))")
            .arg(character);
    // “道路”“线路”“通道”这样的是普通的词。
    const QString road =
        QStringLiteral(
            R"((?:%1{1,10}?(?:大道|大街|胡同|(?<![道公铁鐵线線网網电電思])路|(?<![通频頻渠管赛賽轨軌跑隧航街知国國省县縣])道|(?<![农農乡鄉])村|[街巷弄])(?:[一二三四五六七八九十东東南西北中]{1,2}段|[东東南西北中](?= ?\d))?))")
            .arg(character);
    // “3号线”是地铁。
    const QString number = QStringLiteral(R"( ?\d{1,5}(?:[-之]\d{1,4})? ?[号號弄](?![线線码碼]))");
    // 门牌后面的小区、楼和房间。
    const QString rest =
        QStringLiteral(
            R"((?:(?: ?(?:%1|[A-Za-z\d]){1,14}?(?:单元|單元|大厦|大廈|广场|廣場|中心|公寓|[号號][楼樓]?|[区區园園苑城院楼樓栋棟幢座塔层層室]))+(?: ?\d{3,5}(?!\d))?)?)")
            .arg(character);
    const QString room = QStringLiteral(R"((?:\d{1,2} ?(?:单元|單元) ?\d{2,5}(?:[室号號])?|\d{2,5} ?室))");
    // 英文地址的门牌号和街道，每个词的首字母大写。逗号可能认成全角的，后面的空格可能丢掉。
    const QString street =
        QStringLiteral(R"((?<![\w.,])\d{1,6}[A-Z]?(?: (?:[A-Z][A-Za-z.'’]*|\d{1,3}(?:st|nd|rd|th))){1,6}?)");
    const QString city =
        QStringLiteral(R"((?:[,，] ?[A-Z\d#][\w.'’#-]*(?: [\w.'’#-]+){0,3}){1,3}[,， ] ?[A-Z]{2} ?\d{5}(?:-\d{4})?)");
    return {
        // 路名和门牌号，前面可以有省、市、区。
        QRegularExpression(region + QStringLiteral("{0,6}") + road + number + rest),
        // 没有门牌号的，要有两级以上的地区。
        QRegularExpression(region + QStringLiteral("{2,6}") + road),
        // 小区、楼和房间号。
        QRegularExpression(region + QStringLiteral("{0,6}") + character
                           + QStringLiteral(R"({0,14} ?[A-Z\d]{1,4} ?(?:号楼|號樓|[栋棟幢座]) ?)") + room),
        QRegularExpression(street + city),
        // 没有城市和邮编的，要以没有别的意思的词结尾。
        QRegularExpression(
            street
            + QStringLiteral(R"( (?:Street|St|Avenue|Ave|Road|Rd|Boulevard|Blvd|Parkway|Pkwy|Highway|Hwy)\b\.?)")),
    };
}

} // namespace

QList<TextRange> findContacts(const QString &text)
{
    static const QList<QRegularExpression> patterns = phonePatterns() + addressPatterns();
    QList<TextRange> contacts;
    for (const QRegularExpression &pattern : patterns) {
        for (const QRegularExpressionMatch &match : pattern.globalMatch(text))
            contacts.append({match.capturedStart(), match.capturedLength()});
    }
    return contacts;
}

} // namespace stasis::platform
