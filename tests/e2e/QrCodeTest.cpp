#include "support/Fixture.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QScrollBar>
#include <QSemaphore>
#include <QSignalSpy>
#include <QThreadPool>

namespace {

// 代替浏览器打开网址。
class FakeBrowser : public QObject {
    Q_OBJECT

public:
    FakeBrowser()
    {
        for (const QString &scheme : {"http", "https"})
            QDesktopServices::setUrlHandler(scheme, this, "open");
    }
    ~FakeBrowser() override
    {
        for (const QString &scheme : {"http", "https"})
            QDesktopServices::unsetUrlHandler(scheme);
    }

    QList<QUrl> opened;

public slots:
    void open(const QUrl &url)
    {
        // 先回到原来的程序，浏览器才能留在最前面。
        QVERIFY(previousAppRestored);
        opened.append(url);
    }
};

// 占住后台线程，销毁或 release() 之前二维码一直识别不完。
class BusyThreads {
public:
    BusyThreads() { occupy(); }
    ~BusyThreads() { release(); }

    void occupy()
    {
        m_count = QThreadPool::globalInstance()->maxThreadCount();
        for (int i = 0; i < m_count; ++i)
            QThreadPool::globalInstance()->start([this] { m_gate.acquire(); });
    }

    void release()
    {
        m_gate.release(std::exchange(m_count, 0));
        QThreadPool::globalInstance()->waitForDone();
    }

private:
    QSemaphore m_gate;
    int m_count = 0;
};

} // namespace

// 识别二维码。
class QrCodeTest : public Fixture {
    Q_OBJECT

private slots:
    void qrCodeInSelectionIsMarked();
    void qrMarkersFollowSelection();
    void qrContentStaysOnScreen_data();
    void qrContentStaysOnScreen();
    void qrContentShowsWhileHovered();
    void qrContentCanBeCopied_data();
    void qrContentCanBeCopied();
    void qrLinkCanBeOpened_data();
    void qrLinkCanBeOpened();
    void longQrContentCanBeScrolled();
    void qrContentStandsOutFromButtons();
    void qrMarkerLeavesSelectionUsable();
    void qrMarkersHideWhileAnnotating();
    void toolbarCoversQrMarker();
    void qrMarkersFollowLongCapture();

private:
    // 内容面板里的文字，和从左到右的按钮。
    QString qrText() const { return qrCard()->findChild<QTextEdit *>()->toPlainText(); }
    QStringList qrButtons() const;
};

QStringList QrCodeTest::qrButtons() const
{
    QList<QToolButton *> buttons = qrCard()->findChildren<QToolButton *>();
    std::ranges::sort(buttons, {}, &QWidget::x);
    QStringList names;
    for (const QToolButton *button : buttons) {
        if (button->isVisible())
            names.append(button->text());
    }
    return names;
}

void QrCodeTest::qrCodeInSelectionIsMarked()
{
    const QPoint inside(300, 200);
    platform::ScreenFrame frame = qrFrame({
        {inside, "你好"},
        {{700, 200}, "在选区外面"},
        {{600, 330}, "只有一半在选区里"},
    });
    // 内容不是文字的没有圆点。
    drawQr(&frame.image, {960, 460}, QStringLiteral("\u0001\u0002\u0003\u0004\u0005\u0006"),
           ZXing::CharacterSet::BINARY);
    frame.image.setDevicePixelRatio(kScale);
    BusyThreads busy;
    openWithSelection(frame);
    const QImage before = shown();
    QVERIFY(repaintsEverythingChangedBy([&] {
        busy.release();
        QTRY_COMPARE(qrMarkers(), QList{inside});
    }));

    // 圆点画在正中，码的四周仍然看得见，也不会截进图片里。
    const QList<QPoint> changed = changedPixels(before, shown());
    const auto [top, bottom] = std::ranges::minmax_element(changed, {}, &QPoint::y);
    const auto [left, right] = std::ranges::minmax_element(changed, {}, &QPoint::x);
    const QRect dot(QPoint(left->x(), top->y()), QPoint(right->x(), bottom->y()));
    QVERIFY((dot.center() - inside * kScale).manhattanLength() <= 2);
    QVERIFY(dot.width() >= 30 && dot.width() <= 60);
    QCOMPARE(difference(exported(), frame.image.copy(QRect(kSelection.topLeft() * kScale, kSelection.size() * kScale))),
             "");
    // 鼠标移上去之前不显示内容。
    QVERIFY(!qrCard());
}

void QrCodeTest::qrMarkersFollowSelection()
{
    const QPoint first(300, 200);
    const QPoint second(660, 200);
    open({qrFrame({{first, "一"}, {second, "二"}})});
    // 第一次还没有识别完就改了选区，结果不能用在新的选区里。
    BusyThreads busy;
    drag(m_overlay, {200, 100}, {400, 300});
    drag(m_overlay, {250, 150}, {610, 150});
    QCOMPARE(m_overlay->selection().topLeft(), QPoint(560, 100));
    busy.release();
    QCoreApplication::processEvents();
    QCOMPARE(qrMarkers(), QList{second});

    // 拖动选区时和工具栏一样收起来，松开后重新识别。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {560, 280});
    QTest::mouseMove(m_overlay, {400, 280});
    QTest::mouseMove(m_overlay, {240, 280});
    QCOMPARE(qrMarkers(), QList<QPoint>());
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {240, 280});
    QTRY_COMPARE(qrMarkers().size(), 2);

    // 识别完之前换过选区又换回来，不会叠上两层圆点。
    busy.occupy();
    for (const QPoint &pos : {QPoint(300, 280), QPoint(320, 280), QPoint(300, 280)}) {
        const QPoint edge(m_overlay->selection().x(), 280);
        drag(m_overlay, edge, pos);
    }
    busy.release();
    QCoreApplication::processEvents();
    QCOMPARE(qrMarkers(), QList{second});

    // 放弃选区以后没有圆点。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {500, 280});
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(qrMarkers(), QList<QPoint>());
}

void QrCodeTest::qrContentStaysOnScreen_data()
{
    QTest::addColumn<QPoint>("code");
    QTest::newRow("中间") << QPoint(400, 300);
    QTest::newRow("左上角") << QPoint(31, 31);
    QTest::newRow("右下角") << QPoint(770, 570);
}

void QrCodeTest::qrContentStaysOnScreen()
{
    QFETCH(QPoint, code);
    const QString text = "https://example.com/" + QString(200, 'a');
    open({qrFrame({{code, text}})});
    // 选区紧贴着二维码，面板显示在选区外面。
    drag(m_overlay, code - QPoint(30, 30), code + QPoint(30, 30));
    QVERIFY(openQrCard(code));
    QCOMPARE(qrText(), text);
    const QRect card = qrCard()->geometry();
    QVERIFY(m_overlay->rect().contains(card));
    QVERIFY(!card.contains(code));
    // 没有盖住别的控件底下。
    for (const QPoint &pos : {card.topLeft(), card.center(), card.bottomRight()})
        QVERIFY(qrCard() == m_overlay->childAt(pos) || qrCard()->isAncestorOf(m_overlay->childAt(pos)));
    // 没有空格的内容也会换行，全部看得见。
    const auto *shownText = qrCard()->findChild<QTextEdit *>();
    QVERIFY(shownText->document()->size().width() <= shownText->viewport()->width());
    QVERIFY(shownText->document()->size().height() <= shownText->viewport()->height());
    QVERIFY(qrCard()->rect().contains(shownText->geometry()));
}

void QrCodeTest::qrContentShowsWhileHovered()
{
    const QPoint first(300, 160);
    const QPoint second(500, 160);
    openWithSelection(qrFrame({{first, "一"}, {second, "二"}}));
    QVERIFY(repaintsEverythingChangedBy([&] { QVERIFY(openQrCard(first)); }));
    QCOMPARE(qrText(), "一");
    // 从圆点移到面板上，经过中间的空隙时不会消失。
    const QRect card = qrCard()->geometry();
    for (int y = first.y(); y < card.y(); ++y) {
        hover(m_overlay, {first.x(), y});
        QVERIFY(qrCard());
    }
    for (QWidget *part : QList<QWidget *>{qrCard()} + qrCard()->findChildren<QWidget *>()) {
        if (part->isVisible())
            hover(part, part->rect().center());
        QVERIFY(qrCard());
    }
    // 移到别处就消失，移到另一个上显示它的内容。
    hover(m_overlay, {400, 330});
    QVERIFY(!qrCard());
    QVERIFY(openQrCard(first));
    hover(m_overlay, second);
    QCOMPARE(qrText(), "二");
    QVERIFY(qrCard()->geometry() != card);

    // 拖着标注经过圆点时不显示内容。
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {380, 300}, {420, 340});
    closeTool();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 320});
    QTest::mouseMove(m_overlay, first);
    QVERIFY(!qrCard());
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, first);
    QVERIFY(openQrCard(first));
    // 鼠标移到另一块屏幕上。
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(m_overlay, &leave);
    QVERIFY(!qrCard());
}

void QrCodeTest::qrContentCanBeCopied_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("文字") << "桌号 12\n扫码点餐";
    QTest::newRow("网址后面还有别的") << "https://example.com 提取码 1234";
    QTest::newRow("其他程序的链接") << "weixin://dl/business/?t=abc";
    QTest::newRow("不完整的网址") << "https:example";
    QTest::newRow("没有写协议") << "example.com/a";
}

// 内容不是网址时只能复制。
void QrCodeTest::qrContentCanBeCopied()
{
    QFETCH(QString, text);
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    QCOMPARE(qrText(), text);
    QCOMPARE(qrButtons(), QStringList{"复制"});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(qrCard(), "复制");
    QCOMPARE(QGuiApplication::clipboard()->text(), text);
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(previousAppRestored);
}

void QrCodeTest::qrLinkCanBeOpened_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QUrl>("url");
    QTest::newRow("https") << "https://example.com/a?b=1&c=%E4%B8%AD#d"
                           << QUrl("https://example.com/a?b=1&c=%E4%B8%AD#d");
    QTest::newRow("http") << "http://example.com" << QUrl("http://example.com");
    QTest::newRow("大写") << "HTTPS://EXAMPLE.COM/A" << QUrl("https://example.com/A");
    QTest::newRow("中文") << "https://example.com/菜单" << QUrl("https://example.com/菜单");
    QTest::newRow("前后有空白") << " https://example.com/a\n" << QUrl("https://example.com/a");
}

void QrCodeTest::qrLinkCanBeOpened()
{
    QFETCH(QString, text);
    QFETCH(QUrl, url);
    FakeBrowser browser;
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    QCOMPARE(qrButtons(), QStringList({"复制", "打开链接"}));
    QGuiApplication::clipboard()->setText("原来的内容");
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(qrCard(), "打开链接");
    QCOMPARE(browser.opened, QList{url});
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible());
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");

    // 链接也可以只复制，和二维码里的一字不差。
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    clickButton(qrCard(), "复制");
    QCOMPARE(QGuiApplication::clipboard()->text(), text);
    QCOMPARE(browser.opened.size(), 1);
}

void QrCodeTest::longQrContentCanBeScrolled()
{
    QStringList lines;
    for (int i = 1; i <= 80; ++i)
        lines.append(QString("第 %1 行").arg(i));
    const QString text = lines.join('\n');
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    const QRect card = qrCard()->geometry();
    QVERIFY(card.height() <= kScreenSize.height() / 2);
    auto *shownText = qrCard()->findChild<QTextEdit *>();
    QScrollBar *bar = shownText->verticalScrollBar();
    QCOMPARE(bar->value(), 0);
    turnWheel(m_overlay, shownText->mapTo(m_overlay, QPoint(5, 5)), -3);
    QVERIFY(bar->value() > 0);
    // 能滚到最后一行。
    const int bottom = bar->maximum() + shownText->viewport()->height();
    QVERIFY(std::abs(bottom - shownText->document()->size().height()) <= 1);
    // 下一次从头显示。
    hover(m_overlay, {500, 350});
    QVERIFY(openQrCard({300, 200}));
    QCOMPARE(bar->value(), 0);
    clickButton(qrCard(), "复制");
    QCOMPARE(QGuiApplication::clipboard()->text(), text);
}

// 内容和按钮的底色不同，看得出哪些是二维码里的文字。
void QrCodeTest::qrContentStandsOutFromButtons()
{
    openWithSelection(qrFrame({{{300, 200}, "https://example.com"}}));
    QVERIFY(openQrCard({300, 200}));
    const QImage card = qrCard()->grab().toImage();
    const auto colorAt = [&](const QWidget *widget, const QPoint &pos) {
        return card.pixelColor(widget->mapTo(qrCard(), pos) * card.devicePixelRatio());
    };
    // 文字和图标旁边的空白。
    const auto *content = qrCard()->findChild<QTextEdit *>();
    const QColor contentColor = colorAt(content, {-3, content->height() / 2});
    QCOMPARE(colorAt(content, {content->width() + 3, content->height() / 2}), contentColor);
    for (const QToolButton *button : qrCard()->findChildren<QToolButton *>())
        QVERIFY(colorAt(button, {2, button->height() / 2}) != contentColor);
}

// 圆点不影响对选区的操作。
void QrCodeTest::qrMarkerLeavesSelectionUsable()
{
    const QPoint code(300, 200);
    openWithSelection(qrFrame({{code, "你好"}}));
    QVERIFY(openQrCard(code));
    drag(m_overlay, code, code + QPoint(20, 10));
    QCOMPARE(m_overlay->selection(), kSelection.translated(20, 10));
    QVERIFY(openQrCard(code));
    // 点面板里的空白没有反应。
    const QImage image = exported();
    QTest::mouseClick(qrCard(), Qt::LeftButton, {}, {2, 2});
    QTest::mouseClick(qrCard(), Qt::RightButton, {}, {2, 2});
    QVERIFY(qrCard());
    QCOMPARE(m_overlay->selection(), kSelection.translated(20, 10));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    doubleClick(m_overlay, code);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
}

// 圆点不能挡住要画标注的地方。
void QrCodeTest::qrMarkersHideWhileAnnotating()
{
    const QPoint code(300, 200);
    openWithSelection(qrFrame({{code, "你好"}}));
    QVERIFY(openQrCard(code));
    QTest::keyClick(m_overlay, Qt::Key_3);
    QCOMPARE(openedTool(), "矩形");
    QVERIFY(!qrCard());
    QCOMPARE(qrMarkers(), QList<QPoint>());
    const QImage before = exported();
    drag(m_overlay, code, code + QPoint(80, 60));
    QVERIFY(exported() != before);
    hover(m_overlay, code);
    QVERIFY(!qrCard());
    closeTool();
    QCOMPARE(qrMarkers(), QList{code});
    QVERIFY(openQrCard(code));
}

// 选区铺满屏幕时工具栏在选区里，可能盖住圆点。鼠标在工具栏上时不显示二维码的内容。
void QrCodeTest::toolbarCoversQrMarker()
{
    const auto selectScreen = [this](const platform::ScreenFrame &frame) {
        open({frame});
        // QTest 把 (0, 0) 当成没有指定位置。
        drag(m_overlay, {1, 1}, {kScreenSize.width(), kScreenSize.height()});
    };
    const auto shownToolbar = [this] {
        const QRect inner = toolbar()->geometry().adjusted(8, 8, -8, -8);
        return shown().copy(QRect(inner.topLeft() * kScale, inner.size() * kScale));
    };
    selectScreen(plainFrame());
    const QPoint covered(toolbar()->geometry().center().x(), toolbar()->y() + 12);
    const QImage before = shownToolbar();
    selectScreen(qrFrame({{covered, "你好"}}));
    QTRY_COMPARE(qrMarkers(), QList{covered});
    QCOMPARE(difference(shownToolbar(), before), "");
    hover(m_overlay, covered);
    QVERIFY(!qrCard());
}

// 长截图停下来以后，翻到二维码那里才有圆点，圆点跟着内容移动。
void QrCodeTest::qrMarkersFollowLongCapture()
{
    ScrollingPage page({1360, 4000});
    // 滚动之后，第二个二维码停在第一个原来的位置。
    drawQr(&page.page, {360, 360}, "第一个");
    drawQr(&page.page, {360, 2060}, QString("很长\n").repeated(80));
    const QPoint code = ScrollingPage::kArea.topLeft() + QPoint(360, 360) / kScale;
    startLongCapture(page);
    page.scrollTo({0, 1700});
    stoppedLongCapture();
    QVERIFY(openQrCard(code));
    QVERIFY(qrText().startsWith("很长"));
    // 在面板上滚动只滚动里面的文字，到头以后也不翻看长图。
    const auto *shownText = qrCard()->findChild<QTextEdit *>();
    const QPoint onText = shownText->mapTo(m_overlay, QPoint(5, 5));
    for (int i = 0; i < 40; ++i)
        turnWheel(m_overlay, onText, 3);
    turnWheel(m_overlay, qrCard()->mapTo(m_overlay, QPoint(2, 2)), 3);
    QVERIFY(qrCard());
    QCOMPARE(qrMarkers(), QList{code});

    // 翻看长图，圆点跟着内容移动，内容面板收起。
    turnWheel(m_overlay, {500, 350}, 1);
    QVERIFY(!qrCard());
    QCOMPARE(qrMarkers(), QList{code + QPoint(0, 60)});
    turnWheel(m_overlay, {500, 350}, 20);
    QCOMPARE(qrMarkers(), QList{code});
    QVERIFY(openQrCard(code));
    QCOMPARE(qrText(), "第一个");
}

static const bool registered = registerTest<QrCodeTest>();

#include "QrCodeTest.moc"
