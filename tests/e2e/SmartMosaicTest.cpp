#include "support/Fixture.h"

namespace {

// 屏幕上的一行文字，只有 secret 是隐私信息。
struct SecretLine {
    QString before;
    QString secret;
    QString after;
};

QPoint secretLinePos(qsizetype line)
{
    return {120, 110 + int(line) * 22};
}

platform::ScreenFrame secretFrame(const QList<SecretLine> &lines)
{
    QList<std::pair<QPoint, QString>> texts;
    for (const auto &[before, secret, after] : lines)
        texts.append({secretLinePos(texts.size()), before + secret + after});
    return textFrame(texts);
}

// covered 里只盖住了隐私信息，同一行里的其他文字和 blank 一样看得见。
void verifyOnlySecretsCovered(const QList<SecretLine> &lines, const QImage &blank, const QImage &covered)
{
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const auto &[before, secret, after] = lines[i];
        const QPoint pos = secretLinePos(i);
        QVERIFY2(isCovered(partOf(covered, textArea(pos, before, secret))), qPrintable(secret));
        // 紧挨着的一两个字可能盖住一点。
        const QRect start = textArea(pos, {}, before.chopped(2));
        const QRect end = textArea(pos, before + secret + after.first(3), after.sliced(3));
        QVERIFY2(partOf(covered, start) == partOf(blank, start), qPrintable(before + secret));
        QVERIFY2(partOf(covered, end) == partOf(blank, end), qPrintable(secret + after));
    }
}

} // namespace

// 智能打码。
class SmartMosaicTest : public Fixture {
    Q_OBJECT

private slots:
    void smartMosaicCoversPrivateContent();
    void smartMosaicLeavesOtherTextAlone();
#ifdef Q_OS_WIN
    void smartMosaicCoversContacts_data();
    void smartMosaicCoversContacts();
    void smartMosaicLeavesTextLikeContactsAlone();
#endif
    void smartMosaicCanBeCorrected();
    void clickingTextCoversItsLine();
    void smartMosaicReportsNothingFound_data();
    void smartMosaicReportsNothingFound();
    void failedSmartMosaicCanBeRetried();
    void smartMosaicWaitsForDrawing();
    void reselectingDiscardsSmartMosaic();
    void smartMosaicCoversWholeLongCapture();
    void smartMosaicFollowsPin();
};

void SmartMosaicTest::smartMosaicCoversPrivateContent()
{
    const QList<SecretLine> lines{
        {"邮箱 ", "zhang.wei@example.com", " 用于接收各种通知"},
        {"手机号码：", "13812345678", "（已经验证过了）"},
        {"备用号码 ", "+86 139 1234 5678", " 只在上班时间接听"},
        {"身份证号 ", "11010519491231002X", " 有效期至 2036.05.01"},
        {"银行卡 ", "6222 0212 3456 7894", " 储蓄卡，尾号不变"},
        {"车牌号 ", "沪A·12345", " 停在地下二层"},
        {"服务器 ", "192.168.31.25", " 端口 2222，已经启动"},
        {"访问密钥 ", "sk-proj-Ab3dEfGh1JkLmN0pQrStUvWx", " 每月更换"},
        {"DB_PASSWORD=", "hunter2Secret!", " DB_PORT=5432"},
        {"密码：", "correct-horse", " 请不要告诉别人"},
        {"password: ", "Tq9(x7Lm2", " 每月更换一次"},
        {"客服座机 ", "021-61234567", " 工作日有人接听"},
        {"收货地址：", "上海市浦东新区世纪大道100号", " 放在门口就行"},
    };
    platform::ScreenFrame frame = secretFrame(lines);
    const QRect code = drawQr(&frame.image, {1060, 260}, "https://example.com");
    frame.image.setDevicePixelRatio(kScale);
    openWithSelection(frame);
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 识别出来的要能选中和调整，所以换成矩形。
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    startSmartMosaic();
    QVERIFY(propertyBar()->findChild<QToolButton *>("rectangle")->isChecked());
    QCOMPARE(smartMosaicStatus(), "正在识别…");
    QVERIFY(repaintsEverythingChangedBy(
        [&] { QTRY_VERIFY_WITH_TIMEOUT(propertyBar()->findChild<QToolButton *>("smartMosaic")->isEnabled(), 20000); }));
    QCOMPARE(smartMosaicStatus(), "盖住了 14 处，漏掉的点一下补上");

    const QImage covered = exported();
    QVERIFY(isCovered(covered.copy(code.translated(-kSelection.topLeft() * kScale))));
    verifyOnlySecretsCovered(lines, blank, covered);
    if (QTest::currentTestFailed())
        return;

    // 算一步，一次撤销全部去掉。
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), covered), "");
}

void SmartMosaicTest::smartMosaicLeavesOtherTextAlone()
{
    openWithSelection(textFrame({
        {{120, 110}, "订单号 202612231234567890 一共 128 件，金额 ¥1,288.00"},
        {{120, 140}, "版本 26.4.1 (20E246) 构建于 2026-12-23 16:22:08"},
        {{120, 170}, "commit 6f41cde8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d5"},
        // 末位校验不对，不是银行卡号。
        {{120, 200}, "流水号 6222021234567890 已经入账"},
        {{120, 230}, "本机地址 127.0.0.1:8080，尺寸 1920 x 1080"},
        {{120, 260}, "const token = readToken2(input); 忘记密码？"},
        {{120, 290}, "password: string; 新iPhone 的 risk-assessment-framework-v2"},
    }));
    const QImage blank = exported();
    runSmartMosaic();
    QCOMPARE(difference(exported(), blank), "");
    QCOMPARE(smartMosaicStatus(), "没有找到隐私信息，点文字盖住整行");
    QVERIFY(!canUndo());
}

#ifdef Q_OS_WIN
// 系统没有识别电话和地址的接口，规则是自己写的。
void SmartMosaicTest::smartMosaicCoversContacts_data()
{
    QTest::addColumn<QList<SecretLine>>("lines");
    QTest::newRow("电话") << QList<SecretLine>{
        {"公司总机 ", "010-12345678转8001", " 周一到周五"}, {"西湖分店 ", "(0571) 8888 8888", " 全年都有人接听"},
        {"传真号：", "02161234567", "，发送之前先联系"},    {"客服 ", "400-820-8820", " 不收长途费用"},
        {"台北店 ", "02-2345-6789", " 需要提前预约"},       {"美国分部 ", "+1 (415) 555-2671", " 时差十六小时"},
        {"纽约 ", "212-555-0187", " 接听的人只说英文"},     {"联系电话：", "61234567", " 没有写明区号"},
    };
    QTest::newRow("地址") << QList<SecretLine>{
        {"我们公司在", "杭州市西湖区文三路478号华星时代广场A座1203", "，欢迎来参观"},
        {"现在我住", "幸福小区3号楼2单元401", "，来之前先联系"},
        {"寄到 ", "北京市海淀区中关村大街27号院3号楼", " 前台会代收"},
        {"老家在", "湖南省长沙县星沙街道开元东路", "，好多年没回去"},
        {"分店开在", "台北市信义区信义路五段7号", "，附近有一家书店"},
        {"办公室 ", "350 Fifth Avenue, New York, NY 10118", " 进门要先登记"},
    };
}

void SmartMosaicTest::smartMosaicCoversContacts()
{
    QFETCH(const QList<SecretLine>, lines);
    openWithSelection(secretFrame(lines));
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    runSmartMosaic();
    verifyOnlySecretsCovered(lines, blank, exported());
}

void SmartMosaicTest::smartMosaicLeavesTextLikeContactsAlone()
{
    openWithSelection(textFrame({
        {{120, 110}, "上海市今天天气很好，全省各市县的道路畅通"},
        {{120, 140}, "地铁10号线国贸站，从安全通道3号门出去"},
        {{120, 170}, "按照市政府100号文件办理，请到3号窗口"},
        {{120, 200}, "端口 8080-9090，价格 3000-4000 元"},
        {{120, 230}, "流水号 6222 0212 3456 7890 已经入账"},
        {{120, 260}, "型号 0001-23456789，会议号 412 345 678"},
        {{120, 290}, "10 Best Way to learn C++, 3 Google Drive files"},
    }));
    const QImage blank = exported();
    runSmartMosaic();
    QCOMPARE(difference(exported(), blank), "");
}
#endif

// 盖住的地方和自己画的矩形一样，可以选中、调整和删除。
void SmartMosaicTest::smartMosaicCanBeCorrected()
{
    const QString phone = "13812345678";
    const QString email = "zhang.wei@example.com";
    openWithSelection(textFrame({{{150, 150}, phone}, {{150, 250}, email}}));
    const QRect phoneArea = textArea({150, 150}, {}, phone);
    const QRect emailArea = textArea({150, 250}, {}, email);
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 指着手机号的箭头不算打过码。
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {300, 200}, phoneArea.center());
    runSmartMosaic();
    QVERIFY(isCovered(partOf(exported(), phoneArea)));
    QVERIFY(isCovered(partOf(exported(), emailArea)));

    // 再点一次不会叠上第二层，删掉以后就露出来。
    const QImage covered = exported();
    runSmartMosaic();
    QCOMPARE(difference(exported(), covered), "");
    clickView(emailArea.center());
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(partOf(exported(), emailArea), partOf(blank, emailArea));
    QVERIFY(isCovered(partOf(exported(), phoneArea)));
    // 删掉的再点一次会重新盖上。
    runSmartMosaic();
    QCOMPARE(difference(exported(), covered), "");
}

// 漏掉的文字点一下就盖住整行，再拖两头调整长度。
void SmartMosaicTest::clickingTextCoversItsLine()
{
    const QString text = "手机号 1234567 没有被识别到";
    openWithSelection(textFrame({{{150, 150}, text}, {{150, 250}, "第二行也要盖住"}}));
    const QRect first = textArea({150, 150}, {}, text);
    const QRect second = textArea({150, 250}, {}, "第二行也要盖住");
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 还没有识别过，点了没有反应。
    clickView(first.center());
    QCOMPARE(difference(exported(), blank), "");

    runSmartMosaic();
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(repaintsEverythingChangedBy([&] { clickView(first.center()); }));
    QVERIFY(isCovered(partOf(exported(), first)));
    QCOMPARE(partOf(exported(), second), partOf(blank, second));
    // 刚盖住的是选中的，拖右边的手柄缩短。
    const QRect changed = [&] {
        const QList<QPoint> pixels = changedPixels(blank, exported());
        const auto [left, right] = std::ranges::minmax_element(pixels, {}, &QPoint::x);
        return QRect(QPoint(left->x(), 0) / kScale, QPoint(right->x(), 0) / kScale).translated(kSelection.topLeft());
    }();
    const QRect number = textArea({150, 150}, "手机号 ", "1234567");
    const QRect rest = textArea({150, 150}, "手机号 1234567 没", "有被识别到");
    drag(m_overlay, {changed.right() + 1, first.center().y()}, {number.right() + 6, first.center().y()});
    QVERIFY(isCovered(partOf(exported(), number)));
    QCOMPARE(partOf(exported(), rest), partOf(blank, rest));

    // 接着点另一行，不用先取消选中。
    clickView(second.center());
    QVERIFY(isCovered(partOf(exported(), second)));
    // 点空白的地方只取消选中，拖动仍然是画矩形。
    const QImage covered = exported();
    clickView({450, 330});
    QCOMPARE(difference(exported(), covered), "");
    QVERIFY(drawnOnce({450, 300, 60, 40}) != covered);
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(partOf(exported(), second), partOf(blank, second));
    QVERIFY(isCovered(partOf(exported(), number)));

    // 用其他工具点文字，不会打码。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    const QImage before = exported();
    clickView(second.center());
    QCOMPARE(difference(exported(), before), "");
    // 用画笔时点一下是补一个圆点，不显示点文字的提示。
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(!smartMosaicStatus().isEmpty());
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    QCOMPARE(smartMosaicStatus(), "");
    clickView(second.center());
    QVERIFY(!isCovered(partOf(exported(), second)));
}

void SmartMosaicTest::smartMosaicReportsNothingFound_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("status");
    QTest::newRow("没有文字") << "" << "没有识别到文字，请手动打码";
    QTest::newRow("没有隐私信息") << "今天天气不错" << "没有找到隐私信息，点文字盖住整行";
}

void SmartMosaicTest::smartMosaicReportsNothingFound()
{
    QFETCH(QString, text);
    QFETCH(QString, status);
    openWithSelection(textFrame({{{150, 150}, text}}));
    const QImage blank = exported();
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), status);
    QCOMPARE(difference(exported(), blank), "");
}

void SmartMosaicTest::failedSmartMosaicCanBeRetried()
{
    const QString phone = "13812345678";
    openWithSelection(textFrame({{{150, 150}, phone}}));
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    memoryFull = true;
    runSmartMosaic();
    memoryFull = false;
    QCOMPARE(smartMosaicStatus(), "没能识别文字，请手动打码");
    QCOMPARE(difference(exported(), blank), "");
    runSmartMosaic();
    QVERIFY(isCovered(partOf(exported(), textArea({150, 150}, {}, phone))));
}

// 识别时可以接着画，画到一半识别完了也不会打断。
void SmartMosaicTest::smartMosaicWaitsForDrawing()
{
    const QString phone = "13812345678";
    openWithSelection(textFrame({{{150, 150}, phone}}));
    const QRect area = textArea({150, 150}, {}, phone);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    startSmartMosaic();
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    variantButtons()[kFilled]->click();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 250});
    QTest::mouseMove(m_overlay, {350, 280});
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QVERIFY(isCovered(partOf(exported(), area)));
    QTest::mouseMove(m_overlay, {400, 300});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(openedTool(), "矩形");
    // 正在画的是选中的，删掉它以后打的码还在。
    const QImage drawn = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QVERIFY(exported() != drawn);
    QVERIFY(isCovered(partOf(exported(), area)));
}

// 识别时换了选区，之前的结果不能画到新的选区里。
void SmartMosaicTest::reselectingDiscardsSmartMosaic()
{
    openWithSelection(textFrame({{{150, 150}, "13812345678"}}));
    const QImage blank = exported();
    startSmartMosaic();
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 300});
    QVERIFY(!m_overlay->hasSelection());
    closeTool();
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(smartMosaicStatus(), "");
    // 上一个选区里识别出的文字也不再有反应。
    runSmartMosaic();
    QVERIFY(exported() != blank);
    QTest::keyClick(m_overlay, Qt::Key_Z, Qt::ControlModifier);
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 300});
    closeTool();
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(smartMosaicStatus(), "");
    clickView({180, 146});
    QCOMPARE(difference(exported(), blank), "");
}

// 长图里翻到别处才看得见的内容也一起处理。
void SmartMosaicTest::smartMosaicCoversWholeLongCapture()
{
    ScrollingPage page({1360, 6000});
    page.page.fill(Qt::white);
    QPainter painter(&page.page);
    QFont font(kInterfaceFont);
    font.setPixelSize(28);
    painter.setFont(font);
    // 滚动时靠这些文字对上相邻的两帧。
    for (int y = 140; y < 5800; y += 44)
        painter.drawText(900, y, QString("第 %1 行").arg(y));
    painter.drawText(120, 300, "13812345678");
    painter.drawText(120, 4000, "13987654321");
    painter.end();
    const QRect code = drawQr(&page.page, {180, 4460}, "https://example.com");
    startLongCapture(page);
    page.scrollTo({0, 4300});
    const QImage blank = stoppedLongCapture();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "盖住了 3 处，漏掉的点一下补上");
    const QImage covered = exported();
    const QPoint start = page.visible(kSelection, {}).topLeft();
    for (const QRect &area : {QRect(110, 270, 240, 40), QRect(110, 3970, 240, 40), code}) {
        const QRect place = area.translated(-start);
        QVERIFY(blank.rect().contains(place));
        QVERIFY(isCovered(covered.copy(place)));
    }
}

// 贴图也能用。移动、翻转或改变大小以后，点文字补上的位置仍然是对的。
void SmartMosaicTest::smartMosaicFollowsPin()
{
    const QString phone = "13812345678";
    const QString missed = "第二行也要盖住";
    PinnedImage *pin = pinSelection(textFrame({{{150, 150}, phone}, {{150, 250}, missed}}));
    const QRect phoneArea = textArea({150, 150}, {}, phone);
    const QRect missedArea = textArea({150, 250}, {}, missed);
    const QPoint missedCenter = missedArea.center() - kSelection.topLeft();
    annotatePin(pin);
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 识别时移动贴图没有影响。
    startSmartMosaic();
    closeTool();
    dragPin(pin, pin->mapFromGlobal(QPoint(400, 300)), {20, 10});
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QVERIFY(isCovered(partOf(copiedPin(pin), phoneArea)));

    // 水平翻转，再从右下角缩小到一半，然后点第二行。
    choosePinMenu(pin, "水平翻转");
    const QPoint corner = kSelection.topLeft() + QPoint(20, 10);
    dragPin(pin, pin->mapFromGlobal(corner + QPoint(kSelection.width() - 1, kSelection.height() - 1)), {-250, -150});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    clickView(corner + QPoint(kSelection.width() - missedCenter.x(), missedCenter.y()) / 2);
    const QImage image = copiedPin(pin).flipped(Qt::Horizontal);
    QVERIFY(isCovered(partOf(image, missedArea)));
    QVERIFY(isCovered(partOf(image, phoneArea)));

    // 识别到一半翻转了贴图，结果对不上了，不画上去。
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    const QImage blank = copiedPin(pin);
    startSmartMosaic();
    choosePinMenu(pin, "水平翻转");
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QCOMPARE(smartMosaicStatus(), "");
    QCOMPARE(difference(copiedPin(pin), blank.flipped(Qt::Horizontal)), "");
}

static const bool registered = registerTest<SmartMosaicTest>();

#include "SmartMosaicTest.moc"
