#include "support/Fixture.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>

namespace {

// 界面最多过这么久就要完全消失，单位是毫秒。
constexpr int kLongestFade = 1000;

// 屏幕上的窗口，不包括贴图。
QList<QWidget *> shownWindows()
{
    QList<QWidget *> windows = QApplication::topLevelWidgets();
    windows.removeIf([](QWidget *window) { return !window->isVisible() || qobject_cast<PinnedImage *>(window); });
    return windows;
}

} // namespace

// 截图结束时，遮罩、标注和工具栏一起很快地淡出。
class ClosingTest : public Fixture {
    Q_OBJECT

private slots:
    void captureFadesAway_data();
    void captureFadesAway();
    void longCaptureFadesAway();
    void captureStaysUntilSaved_data();
    void captureStaysUntilSaved();
    void fadeContinuesAfterPause();
    void fadingCaptureIgnoresKeys();
    void nextCaptureCanStartWhileFading();

private:
    // 执行 finish 结束截图，检查屏幕上的窗口从那时的样子淡出，之后才可以销毁截图界面。
    void checkFade(const std::function<void()> &finish);
};

void ClosingTest::checkFade(const std::function<void()> &finish)
{
    QCoreApplication::processEvents();
    const QList<QWidget *> windows = shownWindows();
    QVERIFY(!windows.isEmpty());
    QList<QImage> before;
    std::ranges::transform(windows, std::back_inserter(before), onDisplay);
    previousAppRestored = false;
    releasedWindows.clear();
    QSignalSpy closed(m_session.get(), &CaptureSession::closed);
    finish();
    QElapsedTimer time;
    time.start();

    // 前台马上交还，鼠标也马上能操作下面的程序。
    QVERIFY(previousAppRestored);
    QCOMPARE(shownWindows(), windows);
    // 阴影的窗口本来就不接收鼠标。
    for (const QWidget *window : windows)
        QVERIFY(releasedWindows.contains(window) || window->objectName() == "panelShadow");

    QList<qreal> opacities;
    while (windows.first()->isVisible()) {
        QVERIFY(time.elapsed() < kLongestFade);
        QCOMPARE(closed.count(), 0);
        opacities.append(windows.first()->windowOpacity());
        for (qsizetype i = 0; i < windows.size(); ++i) {
            QVERIFY(windows[i]->isVisible());
            QCOMPARE(windows[i]->windowOpacity(), opacities.last());
            QCOMPARE(onDisplay(windows[i]), before[i]);
        }
        QTest::qWait(5);
    }
    QCOMPARE(opacities.first(), 1.0);
    QVERIFY(std::ranges::is_sorted(opacities, std::ranges::greater()));
    // 中间至少有几步，不是一下子消失。
    QVERIFY(QSet<qreal>(opacities.begin(), opacities.end()).size() > 3);
    QVERIFY(shownWindows().isEmpty());
    QTRY_COMPARE_WITH_TIMEOUT(closed.count(), 1, 20000);
}

void ClosingTest::captureFadesAway_data()
{
    QTest::addColumn<QKeySequence>("keys");
    QTest::addColumn<bool>("annotated");
    const QList<std::pair<const char *, QKeySequence>> ways{
        {"复制", Qt::Key_Return},
        {"保存", QKeySequence::Save},
        {"固定在屏幕", Shortcuts::shared()->shortcut(pinCommand())},
        {"复制识别到的文字", Shortcuts::shared()->shortcut(extractTextCommand())},
        {"退出", Qt::Key_Escape},
    };
    for (const auto &[name, keys] : ways) {
        QTest::addRow("%s，有标注", name) << keys << true;
        QTest::addRow("%s，没有标注", name) << keys << false;
    }
}

void ClosingTest::captureFadesAway()
{
    QFETCH(QKeySequence, keys);
    QFETCH(bool, annotated);
    QSettings().setValue("output/savesDirectly", true);
    open({textFrame({{{120, 100}, "Stasis"}}), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    if (annotated) {
        openShape(Tool::Rectangle, kFilled);
        drag(m_overlay, {200, 150}, {300, 250});
    }
    checkFade([&] { QTest::keySequence(m_overlay, keys); });
}

// 滚动时截图窗口已经收起，淡出的是选区外的遮罩、把手、工具栏和缩略图，还有后两个的阴影。
void ClosingTest::longCaptureFadesAway()
{
    ScrollingPage page;
    startLongCapture(page);
    QCOMPARE(shownWindows().size(), 7);
    // 离屏模式会激活后来显示的缩略图，真实系统不会。
    QCoreApplication::processEvents();
    scrollToolbar()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    checkFade([this] { QTest::keyClick(scrollToolbar(), Qt::Key_Return); });
    QVERIFY(!FakeStream::current);
    QVERIFY(!FakeOutsideClicks::current);
}

void ClosingTest::captureStaysUntilSaved_data()
{
    QTest::addColumn<bool>("isLong");
    QTest::newRow("截图") << false;
    QTest::newRow("长截图") << true;
}

// 点了保存马上弹出对话框，截图界面在它下面保持原样，选好位置以后才淡出。
void ClosingTest::captureStaysUntilSaved()
{
    QFETCH(bool, isLong);
    ScrollingPage page;
    if (isLong) {
        startLongCapture(page);
        QCoreApplication::processEvents();
        scrollToolbar()->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    }
    const QTemporaryDir directory;
    const QString path = directory.filePath("截图.png");
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    checkFade([&] {
        const QList<QWidget *> windows = shownWindows();
        QList<QImage> before;
        std::ranges::transform(windows, std::back_inserter(before), onDisplay);
        saveWith([&](QFileDialog *dialog) {
            // 收尾要放在检查之前，检查失败时对话框才会关闭。
            const auto close = qScopeGuard([&] { QMetaObject::invokeMethod(dialog, "accept"); });
            dialog->selectFile(path);
            QVERIFY(dialogsRaised);
            QTest::qWait(kLongestFade);
            for (qsizetype i = 0; i < windows.size(); ++i) {
                QVERIFY(windows[i]->isVisible());
                QCOMPARE(windows[i]->windowOpacity(), 1.0);
                QCOMPARE(onDisplay(windows[i]), before[i]);
            }
            QVERIFY(finished.isEmpty() && !previousAppRestored);
            // 页面在对话框下面滚动，不再接着拼进长图。
            QVERIFY(!FakeStream::current && !FakeOutsideClicks::current);
        });
        QCOMPARE(finished.count(), 1);
        QVERIFY(QFile::exists(path));
        QVERIFY(!dialogsRaised);
    });
}

// 系统关闭对话框、切换程序时，主线程会停一下，之后从原来的地方接着淡出，不会一下子跳过去。
void ClosingTest::fadeContinuesAfterPause()
{
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    qreal last = 1;
    while (m_overlay->isVisible()) {
        QThread::msleep(100);
        QCoreApplication::processEvents();
        const qreal opacity = m_overlay->windowOpacity();
        QVERIFY2(last - opacity < 0.3, qPrintable(QString("从 %1 跳到 %2").arg(last).arg(opacity)));
        last = opacity;
    }
}

// 淡出时按键已经属于别的程序，多按的一下不会再复制一次，也不会改动画面。
void ClosingTest::fadingCaptureIgnoresKeys()
{
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Return);
    QCOMPARE(finished.count(), 1);
    const QImage image = exported();
    QGuiApplication::clipboard()->clear();
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Escape, Qt::Key_Backspace})
        QTest::keyClick(m_overlay->windowHandle(), key);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(m_overlay->isVisible());
    QCOMPARE(finished.count(), 1);
    QVERIFY(QGuiApplication::clipboard()->image().isNull());
    QCOMPARE(exported(), image);
}

void ClosingTest::nextCaptureCanStartWhileFading()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);
    const std::unique_ptr<CaptureSession> fading = std::move(m_session);
    const QWidget *old = m_overlay;
    QSignalSpy closed(fading.get(), &CaptureSession::closed);
    open({plainFrame()});
    QVERIFY(old->isVisible());
    QVERIFY(closed.wait());
    QVERIFY(!old->isVisible());
    // 新的截图不受影响，还能恢复刚才的选区。
    QVERIFY(m_overlay->isVisible() && m_overlay->isEnabled());
    QCOMPARE(m_overlay->windowOpacity(), 1.0);
    QTest::keyClick(m_overlay, Qt::Key_Space);
    QCOMPARE(m_overlay->selection(), kSelection);
}

static const bool registered = registerTest<ClosingTest>();

#include "ClosingTest.moc"
