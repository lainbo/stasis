#include "support/Fixture.h"

#include "ui/ShortcutField.h"

#include <QApplication>
#include <QMessageBox>
#include <QPushButton>

// 把改过的快捷键恢复成默认的，只恢复一项，或者全部恢复。
class RestoreShortcutTest : public Fixture {
    Q_OBJECT

private slots:
    void singleShortcutCanBeRestored();
    void clearedShortcutCanBeRestored();
    void takenDefaultCannotBeRestored();
    void restoringCancelsChange();
    void defaultShortcutsCanBeRestored();
    void swappedGlobalShortcutsCanBeRestored();
    void takenDefaultGlobalShortcutIsReported();

private:
    // name 那一行里恢复默认的图标，没有改过时不显示，返回空。
    QPushButton *restoreButton(const QString &name) const;
    // 点设置窗口里的“全部恢复默认”，在弹出的提示里点 choice。
    void restoreDefaultShortcuts(const QString &choice);
};

QPushButton *RestoreShortcutTest::restoreButton(const QString &name) const
{
    auto *button = shortcutRow(name)->findChild<QPushButton *>("restore");
    return button->isVisible() ? button : nullptr;
}

void RestoreShortcutTest::restoreDefaultShortcuts(const QString &choice)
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

// 改过的一行有一个图标，点一下只恢复这一项，别的不变。
void RestoreShortcutTest::singleShortcutCanBeRestored()
{
    openShortcuts();
    QVERIFY(!restoreButton("截图"));
    const QPoint field = shortcutRow("截图")->findChild<ui::ShortcutField *>()->pos();
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("长截图", Qt::Key_J);
    QVERIFY(!restoreButton("录屏"));
    QCOMPARE(restoreButton("截图")->toolTip(), nativeKeys("恢复默认的 Ctrl+Opt+A"));
    // 图标出现时，旁边的框不动。
    QCOMPARE(shortcutRow("截图")->findChild<ui::ShortcutField *>()->pos(), field);

    QTest::mouseClick(restoreButton("截图"), Qt::LeftButton);
    QCOMPARE(shownShortcut("截图"), nativeKeys("Ctrl+Opt+A"));
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    QVERIFY(!restoreButton("截图"));
    QCOMPARE(shownShortcut("长截图"), "J");
    QVERIFY(restoreButton("长截图"));

    // 重新打开设置，改过的仍然看得出来。
    openShortcuts();
    QVERIFY(!restoreButton("截图"));
    QVERIFY(restoreButton("长截图"));
    // 用键盘也能恢复。
    restoreButton("长截图")->setFocus(Qt::TabFocusReason);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Space);
    QCOMPARE(shownShortcut("长截图"), "L");
}

void RestoreShortcutTest::clearedShortcutCanBeRestored()
{
    openShortcuts();
    startChanging("长截图");
    clickPushButton(m_settings.get(), "清除");
    QCOMPARE(shownShortcut("长截图"), "未设置");
    QTest::mouseClick(restoreButton("长截图"), Qt::LeftButton);
    QCOMPARE(shownShortcut("长截图"), "L");

    // 默认就没有快捷键的。
    changeShortcut("全屏截图", Qt::Key_F2);
    QCOMPARE(restoreButton("全屏截图")->toolTip(), "恢复默认，不设快捷键");
    QTest::mouseClick(restoreButton("全屏截图"), Qt::LeftButton);
    QCOMPARE(shownShortcut("全屏截图"), "未设置");
    QCOMPARE(registeredShortcut(fullScreenCommand()), QKeySequence());
}

// 默认的键已经给了别的功能，或者被其他程序占用，恢复不了，说明原因，原来的快捷键照常使用。
void RestoreShortcutTest::takenDefaultCannotBeRestored()
{
    openShortcuts();
    changeShortcut("长截图", Qt::Key_J);
    changeShortcut("录屏", Qt::Key_L);
    QTest::mouseClick(restoreButton("长截图"), Qt::LeftButton);
    QCOMPARE(shortcutProblem("长截图"), "L 已用于“录屏”，请换一个");
    QCOMPARE(shownShortcut("长截图"), "J");

    changeShortcut("截图", Qt::Key_F1);
    takenHotkeys = {captureCommand().defaultShortcut};
    QTest::mouseClick(restoreButton("截图"), Qt::LeftButton);
    QCOMPARE(shortcutProblem("截图"), nativeKeys("Ctrl+Opt+A 不能用，可能被其他程序占用了，请换一个"));
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
}

// 正在等用户按键时点图标，不再等，直接恢复。
void RestoreShortcutTest::restoringCancelsChange()
{
    openShortcuts();
    changeShortcut("截图", Qt::Key_F1);
    startChanging("截图");
    QTest::mouseClick(restoreButton("截图"), Qt::LeftButton);
    QCOMPARE(shownShortcut("截图"), nativeKeys("Ctrl+Opt+A"));
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    QCOMPARE(registeredShortcut(pinCopiedCommand()), pinCopiedCommand().defaultShortcut);
}

void RestoreShortcutTest::defaultShortcutsCanBeRestored()
{
    openShortcuts();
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
    changeShortcut("全屏截图", Qt::Key_F2);
    restoreDefaultShortcuts("取消");
    QCOMPARE(shownShortcut("箭头"), "J");
    restoreDefaultShortcuts("恢复默认");
    QCOMPARE(shownShortcut("箭头"), "1");
    QCOMPARE(shownShortcut("截图"), nativeKeys("Ctrl+Opt+A"));
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    // 默认没有快捷键的也恢复。
    QCOMPARE(shownShortcut("全屏截图"), "未设置");
    QVERIFY(!button->isEnabled());
}

void RestoreShortcutTest::swappedGlobalShortcutsCanBeRestored()
{
    openShortcuts();
    const QKeySequence capture = captureCommand().defaultShortcut;
    const QKeySequence pin = pinCopiedCommand().defaultShortcut;
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("固定剪贴板里的图片", capture[0].key(), capture[0].keyboardModifiers());
    changeShortcut("截图", pin[0].key(), pin[0].keyboardModifiers());
    QCOMPARE(registeredShortcut(captureCommand()), pin);
    QCOMPARE(registeredShortcut(pinCopiedCommand()), capture);
    restoreDefaultShortcuts("恢复默认");
    QCOMPARE(shortcutProblem("截图"), "");
    QCOMPARE(shortcutProblem("固定剪贴板里的图片"), "");
    QCOMPARE(registeredShortcut(captureCommand()), capture);
    QCOMPARE(registeredShortcut(pinCopiedCommand()), pin);
}

void RestoreShortcutTest::takenDefaultGlobalShortcutIsReported()
{
    openShortcuts();
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("箭头", Qt::Key_J);
    takenHotkeys = {captureCommand().defaultShortcut};
    restoreDefaultShortcuts("恢复默认");
    QCOMPARE(shownShortcut("箭头"), "1");
    // 刚才在“标注”里，切回来才看得到原因。
    QCOMPARE(shownShortcut("截图"), nativeKeys("Ctrl+Opt+A"));
    QCOMPARE(shortcutProblem("截图"), nativeKeys("Ctrl+Opt+A 不能用，可能被其他程序占用了，请换一个"));
    QCOMPARE(shortcutProblem("固定剪贴板里的图片"), "");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
    changeShortcut("截图", Qt::Key_F1);
    QCOMPARE(shortcutProblem("截图"), "");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
}

static const bool registered = registerTest<RestoreShortcutTest>();

#include "RestoreShortcutTest.moc"
