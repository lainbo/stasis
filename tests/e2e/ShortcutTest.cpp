#include "support/Fixture.h"

#include <QApplication>
#include <QClipboard>
#include <QMessageBox>
#include <QSignalSpy>

// 快捷键和它的设置。
class ShortcutTest : public Fixture {
    Q_OBJECT

private slots:
    void shortcutsOpenEveryTool();
    void shortcutsRunEveryFeature();
    void shortcutsWaitForSelection();
    void shortcutsIgnoreHeldMouse();
    void shortcutsLeaveInputsAlone();
    void heldShortcutRunsOnce();
    void shortcutsWorkWhileScrolling();
    void shortcutsWorkOnlyWhileAnnotatingPin();
    void shortcutCanBeChanged();
    void unusableShortcutsAreExplained_data();
    void unusableShortcutsAreExplained();
    void shortcutCanBeCleared();
    void changingShortcutCanBeCanceled();
    void captureShortcutCanBeChanged();
    void shiftedDigitIsShownAsDigit();
    void defaultShortcutsCanBeRestored();
    void swappedGlobalShortcutsCanBeRestored();
    void takenDefaultGlobalShortcutIsReported();
    void changedShortcutsReachOpenPins();

private:
    // 点设置窗口里的“全部恢复默认”，在弹出的提示里点 choice。
    void restoreDefaultShortcuts(const QString &choice);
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
    Shortcuts::shared()->setShortcut(pinCommand(), Qt::Key_C);
    open({plainFrame()});
    hover(m_overlay, {300, 200});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    for (const Qt::Key key : {Qt::Key_1, Qt::Key_L, Qt::Key_O})
        QTest::keyClick(m_overlay, key);
    QVERIFY(!scrollToolbar());
    QCOMPARE(finished.count(), 0);
    // 还没有选区时，放大镜的按键仍然有效，即使同一个键在选好区域后有别的用处。
    QGuiApplication::clipboard()->clear();
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(QGuiApplication::clipboard()->text(), "#ffffff");
    QCOMPARE(pins().size(), 0);

    openWithSelection();
    QCOMPARE(openedTool(), "");
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(pins().size(), 1);

    // 放弃选区以后也不再有效。
    openWithSelection();
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 200});
    QVERIFY(!m_overlay->hasSelection());
    QTest::keyClick(m_overlay, Qt::Key_L);
    QVERIFY(!scrollToolbar());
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

void ShortcutTest::shortcutsLeaveInputsAlone()
{
    clickAndType({200, 200}, "字");
    typeKeys("l1fo");
    QCOMPARE(textEditor()->toPlainText(), "字l1fo");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    typeNextNumber("23");
    QCOMPARE(nextNumberInput()->text(), "23");
    QCOMPARE(openedTool(), "序号");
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
    openSettings();
    // 列出工具栏里的全部工具，显示现在的快捷键。
    for (const ToolSpec &spec : toolSpecs())
        QCOMPARE(shownShortcut(spec.name), spec.defaultShortcut.toString(QKeySequence::NativeText));
    QCOMPARE(shownShortcut("长截图"), "L");
    QCOMPARE(shownShortcut("保存"), nativeKeys("⌘ S"));

    changeShortcut("箭头", Qt::Key_J);
    QCOMPARE(shownShortcut("箭头"), "J");
    changeShortcut("长截图", Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(shownShortcut("长截图"), nativeKeys("⇧ ⌘ L"));
    changeShortcut("复制", Qt::Key_Y);
    QCOMPARE(shortcutProblem("复制"), "");

    // 重新打开设置，仍然是改过的。
    openSettings();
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

void ShortcutTest::unusableShortcutsAreExplained_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<Qt::Key>("key");
    QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
    QTest::addColumn<QString>("problem");
    const auto add = [](const char *row, const char *name, Qt::Key key, Qt::KeyboardModifiers modifiers,
                        const char *problem) { QTest::newRow(row) << name << key << modifiers << nativeKeys(problem); };
    const Qt::KeyboardModifiers global = captureCommand().defaultShortcut[0].keyboardModifiers();
    add("别的功能", "箭头", Qt::Key_L, {}, "L 已用于“长截图”，请换一个");
    add("开始截图", "箭头", Qt::Key_A, global, "⌃ ⌥ A 已用于“截图”，请换一个");
    add("移动鼠标", "箭头", Qt::Key_W, {}, "W 已用于“移动鼠标”，请换一个");
    add("移动鼠标，方向键", "箭头", Qt::Key_Up, Qt::KeypadModifier, "↑ 已用于“移动鼠标”，请换一个");
    add("移动鼠标，按住 Shift", "箭头", Qt::Key_D, Qt::ShiftModifier, "⇧ D 已用于“移动鼠标”，请换一个");
    add("回车", "箭头", Qt::Key_Return, {}, "↵ 已用于“复制”，请换一个");
    add("删除", "箭头", Qt::Key_Backspace, {}, "⌫ 已用于“删除标注”，请换一个");
    add("撤销", "箭头", Qt::Key_Z, Qt::ControlModifier, "⌘ Z 已用于“撤销”，请换一个");
    add("以前的截图", "箭头", Qt::Key_Comma, {}, ", 已用于“上一次截图”，请换一个");
    add("以前的截图，按住 Shift", "箭头", Qt::Key_Period, Qt::ShiftModifier, "⇧ . 已用于“下一次截图”，请换一个");
    add("恢复选区", "箭头", Qt::Key_Space, {}, "Space 已用于“恢复上次的选区”，请换一个");
    add("重做", "箭头", Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier, "⇧ ⌘ Z 已用于“重做”，请换一个");
    // 显示鼠标指针在框选前也能用，不能占用那时的键。
    add("复制颜色", "显示鼠标指针", Qt::Key_C, {}, "C 已用于“复制颜色”，请换一个");
    add("复制颜色，按住 Shift", "显示鼠标指针", Qt::Key_C, Qt::ShiftModifier, "⇧ C 已用于“复制颜色”，请换一个");
    add("切换坐标", "显示鼠标指针", Qt::Key_P, {}, "P 已用于“切换坐标的起点”，请换一个");
    add("只识别窗口", "显示鼠标指针", Qt::Key_Tab, {}, "⇥ 已用于“切换只识别窗口”，请换一个");
    // 单独一个字母会让用户在别的程序里打不出这个字母。
    add("截图只有字母", "截图", Qt::Key_X, {}, "要加上 ⌘、⌃ 或 ⌥，否则会影响打字");
    add("截图只加 Shift", "截图", Qt::Key_X, Qt::ShiftModifier, "要加上 ⌘、⌃ 或 ⌥，否则会影响打字");
    add("固定上次复制的图片只有字母", "固定上次复制的图片", Qt::Key_X, {}, "要加上 ⌘、⌃ 或 ⌥，否则会影响打字");
    add("两个全局快捷键相同", "固定上次复制的图片", Qt::Key_A, global, "⌃ ⌥ A 已用于“截图”，请换一个");
    add("截图被占用", "截图", Qt::Key_X, Qt::ControlModifier, "⌘ X 不能用，可能被其他程序占用了，请换一个");
}

void ShortcutTest::unusableShortcutsAreExplained()
{
    QFETCH(QString, name);
    QFETCH(Qt::Key, key);
    QFETCH(Qt::KeyboardModifiers, modifiers);
    QFETCH(QString, problem);
    takenHotkeys = {Qt::ControlModifier | Qt::Key_X};
    openSettings();
    const QString before = shownShortcut(name);
    changeShortcut(name, key, modifiers);
    QCOMPARE(shortcutProblem(name), problem);
    // 接着按别的键就行，不用再点一次。
    QCOMPARE(shownShortcut(name), "按下新的快捷键");
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_J, Qt::ControlModifier);
    QCOMPARE(shortcutProblem(name), "");
    QCOMPARE(shownShortcut(name), nativeKeys("⌘ J"));
    QVERIFY(before != nativeKeys("⌘ J"));
}

void ShortcutTest::shortcutCanBeCleared()
{
    openSettings();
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
    openSettings();
    startChanging("截图");
    QTest::mouseClick(shortcutRow("截图")->findChild<QAbstractButton *>("clear"), Qt::LeftButton);
    QCOMPARE(shownShortcut("截图"), "未设置");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
}

void ShortcutTest::changingShortcutCanBeCanceled()
{
    openSettings();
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
    QCOMPARE(shownShortcut("保存"), nativeKeys("⌘ S"));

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
    QCOMPARE(shownShortcut("长截图"), nativeKeys("⌘ W"));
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
    openSettings();
    QCOMPARE(shownShortcut("截图"), nativeKeys("⌃ ⌥ A"));
    QCOMPARE(shownShortcut("固定上次复制的图片"), nativeKeys("⌃ ⌥ V"));
    startChanging("截图");
    // 等用户按键时全部停用，否则按下现在的快捷键会开始截图，也录不到。
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
    QCOMPARE(registeredShortcut(pinCopiedCommand()), QKeySequence());
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_4, Qt::ControlModifier | Qt::AltModifier);
    QCOMPARE(shownShortcut("截图"), nativeKeys("⌥ ⌘ 4"));
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::ControlModifier | Qt::AltModifier | Qt::Key_4));
    QCOMPARE(registeredShortcut(pinCopiedCommand()), pinCopiedCommand().defaultShortcut);
    // Qt 把 Windows 徽标键叫作 Meta，用户看到的是 Win。
    changeShortcut("截图", Qt::Key_A, Qt::MetaModifier | Qt::ControlModifier);
    QCOMPARE(shownShortcut("截图"), nativeKeys("⌃ ⌘ A"));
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

void ShortcutTest::shiftedDigitIsShownAsDigit()
{
    openSettings();
    // 按住 Shift 再按 1，系统报告的是“!”。
    changeShortcut("箭头", Qt::Key_Exclam, Qt::ShiftModifier);
    QCOMPARE(shownShortcut("箭头"), nativeKeys("⇧ 1"));
}

void ShortcutTest::restoreDefaultShortcuts(const QString &choice)
{
    QTimer::singleShot(0, this, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        for (QAbstractButton *button : box->buttons()) {
            if (button->text() == choice)
                button->click();
        }
    });
    QTest::mouseClick(m_settings->findChild<QAbstractButton *>("restoreDefaults"), Qt::LeftButton);
}

void ShortcutTest::defaultShortcutsCanBeRestored()
{
    openSettings();
    const auto *button = m_settings->findChild<QAbstractButton *>("restoreDefaults");
    // 没有改过时不能点。
    QVERIFY(!button->isEnabled());
    changeShortcut("箭头", Qt::Key_J);
    QVERIFY(button->isEnabled());
    // 改回原来的，等于没有改过。
    changeShortcut("箭头", Qt::Key_1);
    QVERIFY(!button->isEnabled());

    changeShortcut("箭头", Qt::Key_J);
    changeShortcut("截图", Qt::Key_F1);
    restoreDefaultShortcuts("取消");
    QCOMPARE(shownShortcut("箭头"), "J");
    restoreDefaultShortcuts("恢复默认");
    QCOMPARE(shownShortcut("箭头"), "1");
    QCOMPARE(shownShortcut("截图"), nativeKeys("⌃ ⌥ A"));
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    QVERIFY(!button->isEnabled());
}

void ShortcutTest::swappedGlobalShortcutsCanBeRestored()
{
    openSettings();
    const QKeySequence capture = captureCommand().defaultShortcut;
    const QKeySequence pin = pinCopiedCommand().defaultShortcut;
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("固定上次复制的图片", capture[0].key(), capture[0].keyboardModifiers());
    changeShortcut("截图", pin[0].key(), pin[0].keyboardModifiers());
    QCOMPARE(registeredShortcut(captureCommand()), pin);
    QCOMPARE(registeredShortcut(pinCopiedCommand()), capture);
    restoreDefaultShortcuts("恢复默认");
    QCOMPARE(shortcutProblem("截图"), "");
    QCOMPARE(shortcutProblem("固定上次复制的图片"), "");
    QCOMPARE(registeredShortcut(captureCommand()), capture);
    QCOMPARE(registeredShortcut(pinCopiedCommand()), pin);
}

void ShortcutTest::takenDefaultGlobalShortcutIsReported()
{
    openSettings();
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("箭头", Qt::Key_J);
    takenHotkeys = {captureCommand().defaultShortcut};
    restoreDefaultShortcuts("恢复默认");
    QCOMPARE(shownShortcut("箭头"), "1");
    // 刚才在“标注”里，切回来才看得到原因。
    QCOMPARE(shownShortcut("截图"), nativeKeys("⌃ ⌥ A"));
    QCOMPARE(shortcutProblem("截图"), nativeKeys("⌃ ⌥ A 不能用，可能被其他程序占用了，请换一个"));
    QCOMPARE(shortcutProblem("固定上次复制的图片"), "");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
    changeShortcut("截图", Qt::Key_F1);
    QCOMPARE(shortcutProblem("截图"), "");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
}

void ShortcutTest::changedShortcutsReachOpenPins()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    openSettings();
    changeShortcut("箭头", Qt::Key_J);
    pin->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(pin));
    QTest::keyClick(pin, Qt::Key_1);
    QCOMPARE(openedTool(), "");
    QTest::keyClick(pin, Qt::Key_J);
    QCOMPARE(openedTool(), "箭头");
}

static const bool registered = registerTest<ShortcutTest>();

#include "ShortcutTest.moc"
