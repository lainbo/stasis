#include "support/Fixture.h"

#include "app/Application.h"
#include "ui/ShortcutField.h"

#include <QApplication>
#include <QClipboard>
#include <QMessageBox>
#include <QSettings>
#include <QSignalSpy>

// 快捷键和它的设置。
class ShortcutTest : public Fixture {
    Q_OBJECT

private slots:
    void shortcutsOpenEveryTool();
    void shortcutsRunEveryFeature();
    void shortcutsWaitForSelection();
    void changedShortcutsUsePreview();
    void magnifierKeepsItsKeys_data();
    void magnifierKeepsItsKeys();
    void shiftedMagnifierKeysRunShortcuts();
    void shortcutsIgnoreHeldMouse();
    void changedShortcutsFollowHeldMouseRules();
    void shiftedColorKeyIsBlockedWhileDragging();
    void shiftedMoveKeysRunShortcuts();
    void shortcutsLeaveInputsAlone();
    void heldShortcutRunsOnce();
    void shortcutsWorkWhileScrolling();
    void shortcutsWorkOnlyWhileAnnotatingPin();
    void shortcutCanBeChanged();
    void restoreShortcutCanBeChanged();
    void windowsOnlyShortcutCanBeChanged();
    void historyShortcutsCanBeChanged();
    void historyShortcutsNeedExactKeys();
    void longShortcutsFitInField();
    void unusableShortcutsAreExplained_data();
    void unusableShortcutsAreExplained();
    void shortcutCanBeCleared();
    void changingShortcutCanBeCanceled();
    void captureShortcutCanBeChanged();
    void fullScreenCaptureNeedsShortcutFromUser();
    void shiftedDigitIsShownAsDigit();
    void savedShortcutsWinOverDefaults_data();
    void savedShortcutsWinOverDefaults();
    void savedShortcutsWinOverGlobalDefaults();
    void changedShortcutsReachOpenPins();
    void takenShortcutAtStartupOpensShortcuts();
};

void ShortcutTest::shortcutsOpenEveryTool()
{
    // 数字键从 1 到 9，最后是 0。
    const QStringList names{"箭头", "直线", "矩形", "圆形", "聚光灯", "文字", "序号", "荧光笔", "马赛克", "画笔"};
    QCOMPARE(names.size(), toolSpecs().size());
    for (int i = 0; i < names.size(); ++i) {
        const int digit = (i + 1) % 10;
        QTest::keyClick(m_overlay, Qt::Key(Qt::Key_0 + digit));
        QCOMPARE(openedTool(), names[i]);
        // 按钮的提示里有快捷键。
        QCOMPARE(buttonIn(toolbar(), names[i])->toolTip(), names[i] + "\t" + QString::number(digit));
    }
    // 再按一次收起，和点按钮一样。小键盘上的数字也可以用。
    QTest::keyClick(m_overlay, Qt::Key_0, Qt::KeypadModifier);
    QCOMPARE(openedTool(), "");
    QTest::keyClick(m_overlay, Qt::Key_1);
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(canUndo());
}

void ShortcutTest::shortcutsRunEveryFeature()
{
    QTest::keyClick(m_overlay, Qt::Key_L);
    QVERIFY(scrollToolbar());
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    QTest::keyClick(scrollToolbar(), Qt::Key_L);
    QVERIFY(!scrollToolbar());

    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_F);
    QCOMPARE(pins().size(), 1);

    openWithSelection(textFrame({{{120, 120}, "OCR 提取文字"}}));
    QGuiApplication::clipboard()->clear();
    QSignalSpy extracted(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_O);
    QVERIFY(extracted.wait());
    QCOMPARE(QGuiApplication::clipboard()->text(), "OCR 提取文字");

    openWithSelection();
    const QImage image = exported();
    QTest::keyClick(m_overlay, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
}

void ShortcutTest::shortcutsWaitForSelection()
{
    Shortcuts::shared()->setShortcut(toolCommand(toolSpec(Tool::Arrow)), Qt::Key_C);
    open({plainFrame()});
    hover(m_overlay, {300, 200});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    for (const Qt::Key key : {Qt::Key_3, Qt::Key_L, Qt::Key_R, Qt::Key_T})
        QTest::keyClick(m_overlay, key);
    QVERIFY(!scrollToolbar());
    QVERIFY(m_overlay->isVisible() && !m_overlay->hasSelection());
    QCOMPARE(finished.count(), 0);
    // 还没有选区时，放大镜的按键仍然有效，即使同一个键在选好区域后有别的用处。
    QGuiApplication::clipboard()->clear();
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(QGuiApplication::clipboard()->text(), "#ffffff");

    openWithSelection();
    QCOMPARE(openedTool(), "");
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(openedTool(), "箭头");

    // 放弃选区以后也不再有效。
    openWithSelection();
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 200});
    QVERIFY(!m_overlay->hasSelection());
    QTest::keyClick(m_overlay, Qt::Key_L);
    QVERIFY(!scrollToolbar());
}

// 还没有选区时，改过的快捷键也直接处理识别出的窗口。
void ShortcutTest::changedShortcutsUsePreview()
{
    openShortcuts();
    changeShortcut("贴到屏幕上", Qt::Key_J);
    changeShortcut("复制", Qt::Key_X, Qt::ControlModifier);
    QCOMPARE(shownShortcut("贴到屏幕上"), "J");
    QCOMPARE(shownShortcut("复制"), nativeKeys("Cmd+X"));

    open({gradientFrame()}, kWindows);
    hover(m_overlay, {400, 300});
    QSignalSpy pinned(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_F);
    QTest::keyClick(m_overlay, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(pinned.count(), 0);
    QTest::keyClick(m_overlay, Qt::Key_J);
    QCOMPARE(pinned.count(), 1);
    QCOMPARE(pins().size(), 1);
    QCOMPARE(pins().first()->geometry(), kFrontWindow);

    open({gradientFrame()}, kWindows);
    hover(m_overlay, {400, 300});
    QTest::keyClick(m_overlay, Qt::Key_X, Qt::ControlModifier);
    const QRect pixels(kFrontWindow.topLeft() * kScale, kFrontWindow.size() * kScale);
    QCOMPARE(difference(QGuiApplication::clipboard()->image(), gradientFrame().image.copy(pixels)), "");
}

void ShortcutTest::magnifierKeepsItsKeys_data()
{
    QTest::addColumn<QKeyCombination>("keys");
    QTest::newRow("C") << QKeyCombination(Qt::Key_C);
    QTest::newRow("P") << QKeyCombination(Qt::Key_P);
}

// 旧版本里可以把放大镜的键设成固定在屏幕的快捷键。放大镜显示着的时候仍然归放大镜用，选好区域以后才固定。
void ShortcutTest::magnifierKeepsItsKeys()
{
    QFETCH(QKeyCombination, keys);
    Shortcuts::shared()->setShortcut(pinCommand(), keys);
    const auto press = [&] { QTest::keyClick(m_overlay, keys.key(), keys.keyboardModifiers()); };
    open({plainFrame({kScreenSize.width(), 0}), plainFrame()});
    hover(m_overlay, {300, 200});
    const QString before = magnifierText("coordinates");
    QGuiApplication::clipboard()->clear();
    press();
    QVERIFY(pins().isEmpty());
    if (keys.key() == Qt::Key_C)
        QCOMPARE(QGuiApplication::clipboard()->text(), "#ffffff");
    else
        QVERIFY(magnifierText("coordinates") != before);

    openWithSelection();
    press();
    QCOMPARE(pins().size(), 1);

    // 关掉放大镜以后，这个键没有别的用处。
    QSettings().setValue("magnifier/enabled", false);
    open({plainFrame()}, kWindows);
    hover(m_overlay, {400, 300});
    press();
    QCOMPARE(pins().size(), 2);
}

// 放大镜只占用单独的 C 和 P，和 Shift 一起按时可以留给别的功能，还没有选区时也有效。
void ShortcutTest::shiftedMagnifierKeysRunShortcuts()
{
    openShortcuts();
    changeShortcut("复制识别到的文字", Qt::Key_C, Qt::ShiftModifier);
    changeShortcut("只框出整个窗口", Qt::Key_P, Qt::ShiftModifier);
    QCOMPARE(shownShortcut("复制识别到的文字"), nativeKeys("Shift+C"));
    QCOMPARE(shownShortcut("只框出整个窗口"), nativeKeys("Shift+P"));

    open({textFrame({{{320, 260}, "窗口里的文字"}, {{120, 560}, "窗口外面"}})}, kWindows);
    hover(m_overlay, {400, 300});
    const QString color = magnifierText("color");
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_C, Qt::ShiftModifier);
    QVERIFY(finished.wait());
    QCOMPARE(QGuiApplication::clipboard()->text(), "窗口里的文字");

    // 按快捷键时的 Shift 不切换颜色的格式，截图没有结束时也一样。
    QCursor::setPos(kInPost);
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);
    const QString coordinates = magnifierText("coordinates");
    QCOMPARE(magnifierText("color"), color);
    QTest::keyClick(m_overlay, Qt::Key_P, Qt::ShiftModifier);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QCOMPARE(magnifierText("color"), color);
    QCOMPARE(magnifierText("coordinates"), coordinates);
}

void ShortcutTest::shortcutsIgnoreHeldMouse()
{
    // 按住鼠标时，按键只用来移动鼠标和取色。
    Shortcuts::shared()->setShortcut(pinCommand(), Qt::Key_C);
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    pressMouse(m_overlay, {200, 150});
    tapKey(m_overlay, Qt::Key_S, 50);
    for (const Qt::Key key : {Qt::Key_3, Qt::Key_L, Qt::Key_C, Qt::Key_F5})
        tapKey(m_overlay, key);
    QCOMPARE(openedTool(), "箭头");
    QVERIFY(!scrollToolbar());
    QCOMPARE(pins().size(), 0);
    releaseMouse(m_overlay);
    QVERIFY(canUndo());
    closeTool();

    // 带 ⌘ 的也一样。
    Shortcuts::shared()->setShortcut(longCaptureCommand(), Qt::ControlModifier | Qt::Key_L);
    pressMouse(m_overlay, {300, 200});
    tapKey(m_overlay, Qt::Key_L, 1, Qt::ControlModifier);
    QVERIFY(!scrollToolbar());
    releaseMouse(m_overlay);
    QTest::keyClick(m_overlay, Qt::Key_L, Qt::ControlModifier);
    QVERIFY(scrollToolbar());

    // 松开鼠标之前按 ⌘C，照常复制。
    openWithSelection();
    pressMouse(m_overlay, {300, 200});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    tapKey(m_overlay, Qt::Key_C, 1, Qt::ControlModifier);
    QCOMPARE(finished.count(), 1);
    openWithSelection();

    // 拖动选区的角时，C 复制颜色。
    QGuiApplication::clipboard()->clear();
    pressMouse(m_overlay, kSelection.topLeft());
    QVERIFY(magnifier(m_overlay));
    tapKey(m_overlay, Qt::Key_C);
    QVERIFY(QGuiApplication::clipboard()->text().startsWith('#'));
    QCOMPARE(pins().size(), 0);
    releaseMouse(m_overlay);
}

// 按住鼠标时能不能用由功能决定，和它现在用哪个键没有关系。
void ShortcutTest::changedShortcutsFollowHeldMouseRules()
{
    const auto pressWhileHeld = [this](const QKeyCombination &keys) {
        pressMouse(m_overlay, {300, 200});
        tapKey(m_overlay, keys.key(), 1, keys.keyboardModifiers());
    };
    // 复制换了键，按住鼠标时照常复制。原来的 ⌘C 给了长截图，按住时不能开始。
    Shortcuts::shared()->setShortcut(copyCommand(), Qt::ControlModifier | Qt::Key_X);
    Shortcuts::shared()->setShortcut(longCaptureCommand(), Qt::ControlModifier | Qt::Key_C);
    openWithSelection();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    pressWhileHeld(Qt::ControlModifier | Qt::Key_C);
    QVERIFY(!scrollToolbar());
    releaseMouse(m_overlay);
    pressWhileHeld(Qt::ControlModifier | Qt::Key_X);
    QCOMPARE(finished.count(), 1);
    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_C, Qt::ControlModifier);
    QVERIFY(scrollToolbar());

    // 不会打出文字的键也一样。
    for (const QKeyCombination &keys : {QKeyCombination(Qt::Key_Home), Qt::ControlModifier | Qt::Key_PageUp}) {
        qDeleteAll(pins());
        Shortcuts::shared()->setShortcut(pinCommand(), keys);
        openWithSelection();
        pressWhileHeld(keys);
        QVERIFY(pins().isEmpty());
        releaseMouse(m_overlay);
        QTest::keyClick(m_overlay, keys.key(), keys.keyboardModifiers());
        QCOMPARE(pins().size(), 1);
    }

    // 按下还没有拖动时，可以换成选中整个窗口。
    for (const Qt::Key key : {Qt::Key_Tab, Qt::Key_X}) {
        Shortcuts::shared()->setShortcut(windowsOnlyCommand(), key);
        QCursor::setPos(kInPost);
        open({plainFrame()}, kWindows);
        hover(m_overlay, kInPost);
        FakeFinder::current->answer(kPostElements);
        QCOMPARE(brightArea(), kPostText);
        pressMouse(m_overlay, kInPost);
        tapKey(m_overlay, key);
        releaseMouse(m_overlay);
        QCOMPARE(m_overlay->selection(), kVisibleBackWindow);
    }
}

// 放大镜的键是 C，按 Shift+C 从不复制颜色。用这个快捷键的功能现在不能用时也一样。
void ShortcutTest::shiftedColorKeyIsBlockedWhileDragging()
{
    const auto isIgnored = [this] {
        QGuiApplication::clipboard()->clear();
        const QSignalSpy finished(m_session.get(), &CaptureSession::finished);
        tapKey(m_overlay, Qt::Key_C, 1, Qt::ShiftModifier);
        return finished.isEmpty() && QGuiApplication::clipboard()->text().isEmpty();
    };
    Shortcuts::shared()->setShortcut(extractTextCommand(), Qt::ShiftModifier | Qt::Key_C);
    // 框选到一半，再拖动选区的角。
    open({plainFrame()});
    pressMouse(m_overlay, {200, 150});
    tapKey(m_overlay, Qt::Key_S, 50);
    QVERIFY(magnifier(m_overlay));
    QVERIFY(isIgnored());
    releaseMouse(m_overlay);
    openWithSelection();
    pressMouse(m_overlay, kSelection.topLeft());
    QVERIFY(magnifier(m_overlay));
    QVERIFY(isIgnored());
    releaseMouse(m_overlay);

    // 标注工具选好区域以后才能用。
    Shortcuts::shared()->setShortcut(extractTextCommand(), Qt::Key_O);
    Shortcuts::shared()->setShortcut(toolCommand(toolSpec(Tool::Arrow)), Qt::ShiftModifier | Qt::Key_C);
    open({plainFrame()});
    hover(m_overlay, {300, 200});
    QVERIFY(magnifier(m_overlay));
    QVERIFY(isIgnored());
}

// 单独的 W、A、S、D 移动鼠标，和 Shift 一起按的可以给别的功能用。
void ShortcutTest::shiftedMoveKeysRunShortcuts()
{
    openShortcuts();
    changeShortcut("贴到屏幕上", Qt::Key_D, Qt::ShiftModifier);
    QCOMPARE(shownShortcut("贴到屏幕上"), nativeKeys("Shift+D"));
    const QPoint mouse(400, 300);
    QCursor::setPos(mouse);
    open({plainFrame()}, kWindows);
    hover(m_overlay, mouse);
    tapKey(m_overlay, Qt::Key_D, 1, Qt::ShiftModifier);
    QCOMPARE(QCursor::pos(), mouse);
    QCOMPARE(pins().size(), 1);
    QCOMPARE(pins().first()->geometry(), kFrontWindow);
}

void ShortcutTest::shortcutsLeaveInputsAlone()
{
    drag(m_overlay, kSelection.topLeft(), {120, 100});
    QTest::keyClick(m_overlay, Qt::Key_Return);
    openWithSelection();
    clickAndType({200, 200}, "字");
    typeKeys("l1 fo");
    QCOMPARE(textEditor()->toPlainText(), "字l1 fo");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    typeNextNumber("23");
    QTest::mouseClick(nextNumberInput(), Qt::LeftButton);
    typeKeys(" ,.");
    QVERIFY(nextNumberInput()->hasFocus());
    QCOMPARE(nextNumberInput()->text(), "23");
    QCOMPARE(openedTool(), "序号");
    // 空格没有恢复上次的选区，, 和 . 没有换成别的截图。
    QCOMPARE(m_overlay->selection(), kSelection);
    QVERIFY(canUndo());
}

void ShortcutTest::heldShortcutRunsOnce()
{
    QTest::simulateEvent(m_overlay, true, Qt::Key_1, Qt::NoModifier, "1", false);
    for (int i = 0; i < 3; ++i)
        QTest::simulateEvent(m_overlay, true, Qt::Key_1, Qt::NoModifier, "1", true);
    QCOMPARE(openedTool(), "箭头");
}

void ShortcutTest::shortcutsWorkWhileScrolling()
{
    // 收在下拉菜单里的工具也一样。
    for (const auto &[key, name] : {std::pair(Qt::Key_3, "矩形"), std::pair(Qt::Key_2, "直线")}) {
        startLongCapture(ScrollingPage());
        QTest::keyClick(scrollToolbar(), key);
        QVERIFY(!scrollToolbar());
        QCOMPARE(openedTool(), name);
    }
}

void ShortcutTest::shortcutsWorkOnlyWhileAnnotatingPin()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    m_view = pin;
    // 拖动贴图时按键也由它接收。
    pressMouse(pin, {100, 50});
    QVERIFY(QTest::qWaitForWindowActive(pin));
    releaseMouse(pin);
    for (const Qt::Key key : {Qt::Key_1, Qt::Key_Escape})
        QTest::keyClick(pin, key);
    QCOMPARE(openedTool(), "");
    QVERIFY(pin->isVisible());

    annotatePin(pin);
    QTest::keyClick(pin, Qt::Key_1);
    QCOMPARE(openedTool(), "箭头");
    QTest::keyClick(pin, Qt::Key_Return);
    QVERIFY(!toolbar()->isVisible());
    QTest::keyClick(pin, Qt::Key_1);
    QVERIFY(!propertyBar()->isVisible());
}

void ShortcutTest::shortcutCanBeChanged()
{
    openShortcuts();
    // 列出工具栏里的全部工具，显示现在的快捷键。
    for (const ToolSpec &spec : toolSpecs())
        QCOMPARE(shownShortcut(spec.name()), spec.defaultShortcut.toString(QKeySequence::NativeText));
    QCOMPARE(shownShortcut("长截图"), "L");
    QCOMPARE(shownShortcut("保存"), nativeKeys("Cmd+S"));

    changeShortcut("箭头", Qt::Key_J);
    QCOMPARE(shownShortcut("箭头"), "J");
    changeShortcut("长截图", Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(shownShortcut("长截图"), nativeKeys("Cmd+Shift+L"));
    changeShortcut("复制", Qt::Key_Y);
    QCOMPARE(shortcutProblem("复制"), "");

    // 重新打开设置，仍然是改过的。
    openShortcuts();
    QCOMPARE(shownShortcut("箭头"), "J");
    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_1);
    QTest::keyClick(m_overlay, Qt::Key_L);
    QCOMPARE(openedTool(), "");
    QVERIFY(!scrollToolbar());
    QTest::keyClick(m_overlay, Qt::Key_J);
    QCOMPARE(openedTool(), "箭头");
    QTest::keyClick(m_overlay, Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
    QVERIFY(scrollToolbar());

    // 原来的 ⌘C 不再复制截图，固定的回车仍然可以。
    for (const auto &[key, modifiers, copies] :
         {std::tuple(Qt::Key_C, Qt::ControlModifier, false), std::tuple(Qt::Key_Y, Qt::NoModifier, true),
          std::tuple(Qt::Key_Return, Qt::NoModifier, true)}) {
        openWithSelection();
        QSignalSpy finished(m_session.get(), &CaptureSession::finished);
        QTest::keyClick(m_overlay, key, modifiers);
        QCOMPARE(finished.count(), copies ? 1 : 0);
    }
}

void ShortcutTest::restoreShortcutCanBeChanged()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);
    openShortcuts();
    QCOMPARE(shownShortcut("恢复上次的选区"), "Space");
    changeShortcut("恢复上次的选区", Qt::Key_X);
    QCOMPARE(shownShortcut("恢复上次的选区"), "X");
    open({plainFrame()});
    QTest::keyClick(m_overlay, Qt::Key_Space);
    QVERIFY(!m_overlay->hasSelection());
    QTest::keyClick(m_overlay, Qt::Key_X);
    QCOMPARE(m_overlay->selection(), kSelection);

    // 空出来的空格可以给别的功能用，之后不能再改回来。
    openShortcuts();
    changeShortcut("箭头", Qt::Key_Space);
    QCOMPARE(shownShortcut("箭头"), "Space");
    changeShortcut("恢复上次的选区", Qt::Key_Space);
    QCOMPARE(shortcutProblem("恢复上次的选区"), "“Space”已用于“箭头”，请换一个");
    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_Space);
    QCOMPARE(openedTool(), "箭头");

    openShortcuts();
    QString shown;
    answerDialogs({answerMessage("恢复默认", &shown)});
    clickPushButton(m_settings.get(), "全部恢复默认");
    QCOMPARE(shownShortcut("恢复上次的选区"), "Space");
    open({plainFrame()});
    QTest::keyClick(m_overlay, Qt::Key_Space);
    QCOMPARE(m_overlay->selection(), kSelection);
}

void ShortcutTest::windowsOnlyShortcutCanBeChanged()
{
    openShortcuts();
    QCOMPARE(shownShortcut("只框出整个窗口"), nativeKeys("Tab"));
    changeShortcut("只框出整个窗口", Qt::Key_X);
    QCOMPARE(shownShortcut("只框出整个窗口"), "X");
    QCursor::setPos(kInPost);
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    QCOMPARE(brightArea(), kPostText);
    QTest::keyClick(m_overlay, Qt::Key_X);
    QCOMPARE(brightArea(), kVisibleBackWindow);
}

void ShortcutTest::historyShortcutsCanBeChanged()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);
    openShortcuts();
    QCOMPARE(shownShortcut("翻到上一张截过的图"), ",");
    QCOMPARE(shownShortcut("翻到下一张截过的图"), ".");
    changeShortcut("翻到上一张截过的图", Qt::Key_K);
    changeShortcut("翻到下一张截过的图", Qt::Key_J, Qt::ControlModifier);
    QCOMPARE(shownShortcut("翻到上一张截过的图"), "K");
    QCOMPARE(shownShortcut("翻到下一张截过的图"), nativeKeys("Cmd+J"));
    // 空出来的 , 可以给别的功能用。
    changeShortcut("箭头", Qt::Key_Comma);
    QCOMPARE(shownShortcut("箭头"), ",");
    changeShortcut("翻到上一张截过的图", Qt::Key_Comma);
    QCOMPARE(shortcutProblem("翻到上一张截过的图"), "“,”已用于“箭头”，请换一个");

    open({plainFrame()});
    QTest::keyClick(m_overlay, Qt::Key_Comma);
    QTest::keyClick(m_overlay, Qt::Key_Comma, Qt::ShiftModifier);
    QVERIFY(!m_overlay->hasSelection());
    QTest::keyClick(m_overlay, Qt::Key_K);
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::keyClick(m_overlay, Qt::Key_Period);
    QVERIFY(m_overlay->hasSelection());
    QTest::keyClick(m_overlay, Qt::Key_J, Qt::ControlModifier);
    QVERIFY(!m_overlay->hasSelection());

    openShortcuts();
    changeShortcut("箭头", Qt::Key_1);
    changeShortcut("翻到上一张截过的图", Qt::Key_Comma);
    changeShortcut("翻到下一张截过的图", Qt::Key_Period);
    QCOMPARE(shownShortcut("翻到上一张截过的图"), ",");
    QCOMPARE(shownShortcut("翻到下一张截过的图"), ".");
    QVERIFY(!m_settings->findChild<QAbstractButton *>("restoreDefaults")->isEnabled());

    // 清除以后不再触发。
    startChanging("翻到上一张截过的图");
    QTest::mouseClick(shortcutRow("翻到上一张截过的图")->findChild<QAbstractButton *>("clear"), Qt::LeftButton);
    QCOMPARE(shownShortcut("翻到上一张截过的图"), "未设置");
    open({plainFrame()});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
}

// 默认是 , 和 .，加了 Shift 就是另一个快捷键。
void ShortcutTest::historyShortcutsNeedExactKeys()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);
    open({plainFrame()});
    QTest::keyClick(m_overlay, Qt::Key_Comma, Qt::ShiftModifier);
    QVERIFY(!m_overlay->hasSelection());
    QTest::keyClick(m_overlay, Qt::Key_Comma);
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::keyClick(m_overlay, Qt::Key_Period, Qt::ShiftModifier);
    QVERIFY(m_overlay->hasSelection());
    QTest::keyClick(m_overlay, Qt::Key_Period);
    QVERIFY(!m_overlay->hasSelection());

    // 加了 Shift 的可以给别的功能用，两个都有效。
    openShortcuts();
    changeShortcut("贴到屏幕上", Qt::Key_Comma, Qt::ShiftModifier);
    QCOMPARE(shownShortcut("贴到屏幕上"), nativeKeys("Shift+,"));
    QCOMPARE(shownShortcut("翻到上一张截过的图"), ",");
    open({plainFrame()}, kWindows);
    QTest::keyClick(m_overlay, Qt::Key_Comma);
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::keyClick(m_overlay, Qt::Key_Comma, Qt::ShiftModifier);
    QCOMPARE(pins().size(), 1);

    // 也可以给它自己用。
    openShortcuts();
    changeShortcut("翻到下一张截过的图", Qt::Key_Period, Qt::ShiftModifier);
    QCOMPARE(shownShortcut("翻到下一张截过的图"), nativeKeys("Shift+."));
}

// 修饰键全按着时，框里也放得下，两边留出空隙。
void ShortcutTest::longShortcutsFitInField()
{
    openShortcuts();
    changeShortcut("截图", Qt::Key_F12, Qt::MetaModifier | Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
    QCOMPARE(shownShortcut("截图"), nativeKeys("Ctrl+Cmd+Opt+Shift+F12"));
    auto *field = shortcutRow("截图")->findChild<ui::ShortcutField *>();
    const QImage image = field->grab().toImage();
    const int middle = image.height() / 2;
    for (const int x : {3, 4, image.width() - 5, image.width() - 4}) {
        for (int y = middle - 6; y <= middle + 6; ++y)
            QCOMPARE(image.pixelColor(x, y), image.pixelColor(4, middle));
    }
}

void ShortcutTest::unusableShortcutsAreExplained_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<Qt::Key>("key");
    QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
    QTest::addColumn<QString>("problem");
    const auto add = [](const char *row, const char *name, Qt::Key key, Qt::KeyboardModifiers modifiers,
                        const char *problem) { QTest::newRow(row) << name << key << modifiers << nativeKeys(problem); };
    const Qt::KeyboardModifiers global = captureCommand().defaultShortcut[0].keyboardModifiers();
    add("别的功能", "箭头", Qt::Key_L, {}, "“L”已用于“长截图”，请换一个");
    add("开始截图", "箭头", Qt::Key_A, global, "“Ctrl+Opt+A”已用于“截图”，请换一个");
    add("移动鼠标", "箭头", Qt::Key_W, {}, "“W”已用于“移动鼠标”，请换一个");
    add("移动鼠标，方向键", "箭头", Qt::Key_Up, Qt::KeypadModifier, "“Up”已用于“移动鼠标”，请换一个");
    add("移动鼠标，按住 Shift", "箭头", Qt::Key_Right, Qt::ShiftModifier, "“Shift+Right”已用于“移动鼠标”，请换一个");
    add("回车", "箭头", Qt::Key_Return, {}, "“Return”已用于“复制”，请换一个");
    add("删除", "箭头", Qt::Key_Backspace, {}, "“Delete”已用于“删除标注”，请换一个");
    add("撤销", "箭头", Qt::Key_Z, Qt::ControlModifier, "“Cmd+Z”已用于“撤销”，请换一个");
    add("接着改", "箭头", Qt::Key_Comma, {}, "“,”已用于“翻到上一张截过的图”，请换一个");
    add("接着改，另一张", "翻到下一张截过的图", Qt::Key_Comma, {}, "“,”已用于“翻到上一张截过的图”，请换一个");
    add("恢复选区", "箭头", Qt::Key_Space, {}, "“Space”已用于“恢复上次的选区”，请换一个");
    add("重做", "箭头", Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier, "“Cmd+Shift+Z”已用于“重做”，请换一个");
    // 这几个在框选前也能用，不能占用那时的键。
    add("只识别窗口，复制颜色", "只框出整个窗口", Qt::Key_C, {}, "“C”已用于“复制颜色”，请换一个");
    add("只识别窗口，恢复选区", "只框出整个窗口", Qt::Key_Space, {}, "“Space”已用于“恢复上次的选区”，请换一个");
    add("恢复选区，复制颜色", "恢复上次的选区", Qt::Key_C, {}, "“C”已用于“复制颜色”，请换一个");
    add("恢复选区，切换坐标", "恢复上次的选区", Qt::Key_P, {}, "“P”已用于“切换坐标的起点”，请换一个");
    add("恢复选区，只识别窗口", "恢复上次的选区", Qt::Key_Tab, {}, "“Tab”已用于“只框出整个窗口”，请换一个");
    add("恢复选区，别的功能", "恢复上次的选区", Qt::Key_L, {}, "“L”已用于“长截图”，请换一个");
    add("复制颜色", "截图里带上鼠标指针", Qt::Key_C, {}, "“C”已用于“复制颜色”，请换一个");
    add("切换坐标", "截图里带上鼠标指针", Qt::Key_P, {}, "“P”已用于“切换坐标的起点”，请换一个");
    add("只识别窗口", "截图里带上鼠标指针", Qt::Key_Tab, {}, "“Tab”已用于“只框出整个窗口”，请换一个");
    add("固定，复制颜色", "贴到屏幕上", Qt::Key_C, {}, "“C”已用于“复制颜色”，请换一个");
    add("提取文字，切换坐标", "复制识别到的文字", Qt::Key_P, {}, "“P”已用于“切换坐标的起点”，请换一个");
    add("保存，复制颜色", "保存", Qt::Key_C, {}, "“C”已用于“复制颜色”，请换一个");
    add("复制，切换坐标", "复制", Qt::Key_P, {}, "“P”已用于“切换坐标的起点”，请换一个");
    // 单独一个字母会让用户在别的程序里打不出这个字母。
    add("截图只有字母", "截图", Qt::Key_X, {}, "要加上 Cmd、Ctrl 或 Opt，否则会影响打字");
    add("截图只加 Shift", "截图", Qt::Key_X, Qt::ShiftModifier, "要加上 Cmd、Ctrl 或 Opt，否则会影响打字");
    add("从剪贴板贴图只有字母", "从剪贴板贴图", Qt::Key_X, {}, "要加上 Cmd、Ctrl 或 Opt，否则会影响打字");
    add("两个全局快捷键相同", "从剪贴板贴图", Qt::Key_A, global, "“Ctrl+Opt+A”已用于“截图”，请换一个");
    add("截图被占用", "截图", Qt::Key_X, Qt::ControlModifier, "Cmd+X 不能用，可能被其他程序占用了，请换一个");
}

void ShortcutTest::unusableShortcutsAreExplained()
{
    QFETCH(QString, name);
    QFETCH(Qt::Key, key);
    QFETCH(Qt::KeyboardModifiers, modifiers);
    QFETCH(QString, problem);
    takenHotkeys = {Qt::ControlModifier | Qt::Key_X};
    openShortcuts();
    const QString before = shownShortcut(name);
    changeShortcut(name, key, modifiers);
    QCOMPARE(shortcutProblem(name), problem);
    // 接着按别的键就行，不用再点一次。
    QCOMPARE(shownShortcut(name), "按下新的快捷键");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_J, Qt::ControlModifier);
    QCOMPARE(shortcutProblem(name), "");
    QCOMPARE(shownShortcut(name), nativeKeys("Cmd+J"));
    QVERIFY(before != nativeKeys("Cmd+J"));
}

void ShortcutTest::shortcutCanBeCleared()
{
    openShortcuts();
    auto *clear = shortcutRow("长截图")->findChild<QAbstractButton *>("clear");
    QVERIFY(!clear->isVisible());
    startChanging("长截图");
    QVERIFY(clear->isVisible());
    QTest::mouseClick(clear, Qt::LeftButton);
    QCOMPARE(shownShortcut("长截图"), "未设置");
    QVERIFY(!clear->isVisible());
    // 已经没有快捷键，不用再清除。
    startChanging("长截图");
    QVERIFY(!clear->isVisible());

    // 空出来的键可以给别的功能用。
    changeShortcut("箭头", Qt::Key_L);
    QCOMPARE(shownShortcut("箭头"), "L");
    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_L);
    QCOMPARE(openedTool(), "箭头");
    for (const QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->defaultAction()->text() == "长截图")
            QVERIFY(button->toolTip().startsWith("长截图\n"));
    }

    // 截图的快捷键也可以清除，之后从菜单栏图标开始截图。
    openShortcuts();
    startChanging("截图");
    QTest::mouseClick(shortcutRow("截图")->findChild<QAbstractButton *>("clear"), Qt::LeftButton);
    QCOMPARE(shownShortcut("截图"), "未设置");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
}

void ShortcutTest::changingShortcutCanBeCanceled()
{
    openShortcuts();
    const auto isUnchanged = [this] {
        return shownShortcut("长截图") == "L" && shortcutProblem("长截图").isEmpty()
            && registeredShortcut(captureCommand()) == captureCommand().defaultShortcut;
    };
    QVERIFY(isUnchanged());
    // 按 Esc，点空白处，点另一个框，关闭窗口。
    changeShortcut("长截图", Qt::Key_1);
    QVERIFY(!shortcutProblem("长截图").isEmpty());
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_Escape);
    QVERIFY(isUnchanged());
    QVERIFY(m_settings->isVisible());

    startChanging("长截图");
    QTest::mouseClick(m_settings.get(), Qt::LeftButton, {}, {5, 5});
    QVERIFY(isUnchanged());

    startChanging("长截图");
    startChanging("保存");
    QCOMPARE(shownShortcut("长截图"), "L");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_Escape);
    QCOMPARE(shownShortcut("保存"), nativeKeys("Cmd+S"));

    // 只按住修饰键时继续等。
    startChanging("长截图");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_Shift);
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_Control);
    QCOMPARE(shownShortcut("长截图"), "按下新的快捷键");
    // 用键盘也能开始换，这时按 ⌘W 不会关闭窗口。
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_Escape);
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_Space);
    QCOMPARE(shownShortcut("长截图"), "按下新的快捷键");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_W, Qt::ControlModifier);
    QVERIFY(m_settings->isVisible());
    QCOMPARE(shownShortcut("长截图"), nativeKeys("Cmd+W"));
    startChanging("长截图");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_L);
    // 按原来的键等于没有改。
    startChanging("长截图");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_L);
    QVERIFY(isUnchanged());

    startChanging("长截图");
    m_settings->close();
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
}

void ShortcutTest::captureShortcutCanBeChanged()
{
    openShortcuts();
    QCOMPARE(shownShortcut("截图"), nativeKeys("Ctrl+Opt+A"));
    QCOMPARE(shownShortcut("从剪贴板贴图"), nativeKeys("Ctrl+Opt+V"));
    startChanging("截图");
    // 等用户按键时全部停用，否则按下现在的快捷键会开始截图，也录不到。
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
    QCOMPARE(registeredShortcut(pinCopiedCommand()), QKeySequence());
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_4, Qt::ControlModifier | Qt::AltModifier);
    QCOMPARE(shownShortcut("截图"), nativeKeys("Cmd+Opt+4"));
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::ControlModifier | Qt::AltModifier | Qt::Key_4));
    QCOMPARE(registeredShortcut(pinCopiedCommand()), pinCopiedCommand().defaultShortcut);
    // Qt 把 Windows 徽标键叫作 Meta，用户看到的是 Win。
    changeShortcut("截图", Qt::Key_A, Qt::MetaModifier | Qt::ControlModifier);
    QCOMPARE(shownShortcut("截图"), nativeKeys("Ctrl+Cmd+A"));
    // F1 这样的键不会打出文字，可以单独用。
    changeShortcut("截图", Qt::Key_F1);
    QCOMPARE(shownShortcut("截图"), "F1");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
    // 改别的功能时也停用，之后恢复成新的。
    startChanging("箭头");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_J);
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
    QCOMPARE(Shortcuts::shared()->shortcut(captureCommand()), QKeySequence(Qt::Key_F1));
}

void ShortcutTest::fullScreenCaptureNeedsShortcutFromUser()
{
    openShortcuts();
    // 不占用按键，用户需要时自己设置。
    QCOMPARE(shownShortcut("全屏截图"), "未设置");
    QCOMPARE(registeredShortcut(fullScreenCommand()), QKeySequence());
    changeShortcut("全屏截图", Qt::Key_F2);
    QCOMPARE(shownShortcut("全屏截图"), "F2");
    QCOMPARE(registeredShortcut(fullScreenCommand()), QKeySequence(Qt::Key_F2));
}

void ShortcutTest::shiftedDigitIsShownAsDigit()
{
    openShortcuts();
    // 按住 Shift 再按 1，系统报告的是“!”。
    changeShortcut("箭头", Qt::Key_Exclam, Qt::ShiftModifier);
    QCOMPARE(shownShortcut("箭头"), nativeKeys("Shift+1"));
}

void ShortcutTest::savedShortcutsWinOverDefaults_data()
{
    QTest::addColumn<QKeyCombination>("keys");
    QTest::addColumn<QString>("other");
    QTest::addColumn<QString>("shown");
    QTest::newRow("延时截图") << QKeyCombination(Qt::Key_T) << "延时截图" << "T";
    QTest::newRow("恢复选区") << QKeyCombination(Qt::Key_Space) << "恢复上次的选区" << "Space";
    QTest::newRow("只识别窗口") << QKeyCombination(Qt::Key_Tab) << "只框出整个窗口" << "Tab";
    QTest::newRow("显示指针") << QKeyCombination(Qt::Key_QuoteLeft) << "截图里带上鼠标指针" << "`";
    QTest::newRow("画笔") << QKeyCombination(Qt::Key_0) << "画笔" << "0";
    QTest::newRow("上一张截图") << QKeyCombination(Qt::Key_Comma) << "翻到上一张截过的图" << ",";
}

// 用户以前设置的键，可能和新版本里新功能的默认键相同。用户设置的照常使用，新功能没有快捷键。
void ShortcutTest::savedShortcutsWinOverDefaults()
{
    QFETCH(QKeyCombination, keys);
    QFETCH(QString, other);
    QFETCH(QString, shown);
    Shortcuts::shared()->setShortcut(pinCommand(), keys);
    const auto pin = [&] {
        qDeleteAll(pins());
        QTest::keyClick(m_overlay, keys.key(), keys.keyboardModifiers());
        return pins().size() == 1;
    };
    openWithSelection();
    QVERIFY(pin());
    open({plainFrame()}, kWindows);
    hover(m_overlay, {400, 300});
    QVERIFY(pin());

    openShortcuts();
    QCOMPARE(shownShortcut(other), "未设置");
    // 键空出来以后，新功能用上它的默认键。
    changeShortcut("贴到屏幕上", Qt::Key_J);
    QCOMPARE(shownShortcut(other), nativeKeys(shown.toUtf8()));
}

void ShortcutTest::savedShortcutsWinOverGlobalDefaults()
{
    const QKeySequence keys = historyCommand().defaultShortcut;
    Shortcuts::shared()->setShortcut(captureCommand(), keys);
    openShortcuts();
    QCOMPARE(shownShortcut("历史截图"), "未设置");
    // 设置窗口等用户按键以后会重新注册全部全局快捷键。
    startChanging("截图");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_Escape);
    QCOMPARE(registeredShortcut(captureCommand()), keys);
    QCOMPARE(registeredShortcut(historyCommand()), QKeySequence());
}

void ShortcutTest::changedShortcutsReachOpenPins()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    openShortcuts();
    changeShortcut("箭头", Qt::Key_J);
    pin->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(pin));
    QTest::keyClick(pin, Qt::Key_1);
    QCOMPARE(openedTool(), "");
    QTest::keyClick(pin, Qt::Key_J);
    QCOMPARE(openedTool(), "箭头");
}

// 启动时快捷键被别的程序占用，点“打开设置”直接到“快捷键”这一页。
void ShortcutTest::takenShortcutAtStartupOpensShortcuts()
{
    takenHotkeys = {captureCommand().defaultShortcut};
    QString shown;
    answerDialogs({answerMessage("打开设置", &shown)});
    const Application application;
    const auto menu = [] {
        for (const QWidget *window : QApplication::topLevelWidgets()) {
            if (qobject_cast<const settings::SettingsWindow *>(window))
                return window->findChild<QListWidget *>();
        }
        return static_cast<QListWidget *>(nullptr);
    };
    QTRY_VERIFY(menu());
    QVERIFY(shown.startsWith("快捷键没有生效\n"));
    QCOMPARE(menu()->currentItem()->text(), "快捷键");
}

static const bool registered = registerTest<ShortcutTest>();

#include "ShortcutTest.moc"
