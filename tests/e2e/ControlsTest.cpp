#include "support/Fixture.h"

#include "trim/TrimWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QTabBar>
#include <QTemporaryDir>
#include <QWindow>

// 设置、拼图和剪辑窗口里的控件：样子、鼠标和键盘的操作。
class ControlsTest : public Fixture {
    Q_OBJECT

private slots:
    void optionsAreSwitches_data() { everyAppearance_data(); }
    void optionsAreSwitches();
    void switchSlides();
    void switchPullsColorAlong_data() { everyAppearance_data(); }
    void switchPullsColorAlong();
    void choicesShareOneRow();
    void choicesFollowArrowKeys();
    void numbersStepAtBothSides();
    void pageScrollsWithBar();
    void folderUsesFreeWidth();
    void buttonsReactToMouse();
    void clickablePartsShowHand();
    void focusIsShown();
    void mainButtonStandsOut_data() { everyAppearance_data(); }
    void mainButtonStandsOut();
    void checkBoxesAreFilled();

private:
    static void everyAppearance_data();
    // widget 里 pos 处现在的颜色。
    static QColor colorAt(QWidget *widget, const QPoint &pos)
    {
        finishFades(widget->window());
        return widget->grab().toImage().pixelColor(pos * widget->devicePixelRatio());
    }
    // 选中的格式下面的说明。
    QString formatDetail() const { return m_settings->findChild<QLabel *>("formatDetail")->text(); }
    QRadioButton *choice(const QString &name) const;
};

QRadioButton *ControlsTest::choice(const QString &name) const
{
    const auto choices = m_settings->findChildren<QRadioButton *>();
    return *std::ranges::find(choices, name, &QRadioButton::text);
}

void ControlsTest::everyAppearance_data()
{
    QTest::addColumn<bool>("isDark");
    QTest::newRow("浅色") << false;
    QTest::newRow("深色") << true;
}

// 选项右边是开关，点一行里的任何地方都能切换。打开时是强调色。
void ControlsTest::optionsAreSwitches()
{
    QFETCH(bool, isDark);
    FakeAppearance::current->changeSystem(isDark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    openSettingsPage("截图");
    QCheckBox *option = settingsOption("复制时也保存一份");
    // 圆钮在右边时露出来的一段。
    const QPoint track(option->width() - 44, option->height() / 2);
    QVERIFY(!option->isChecked());
    QVERIFY(colorAt(option, track) != accentColor());
    bool isOn = false;
    for (const int x : {10, option->width() / 2, option->width() - 20}) {
        QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(x, option->height() / 2));
        isOn = !isOn;
        QCOMPARE(option->isChecked(), isOn);
        QCOMPARE(colorAt(option, track) == accentColor(), isOn);
    }
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
}

// 开关的圆钮滑过去，中途再点一下就从现在的位置往回滑。
void ControlsTest::switchSlides()
{
    openSettingsPage("截图");
    QCheckBox *option = settingsOption("复制时也保存一份");
    const QImage off = option->grab().toImage();
    QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(10, 10));
    auto *slide = runningAnimation(option, "stasisMotion");
    QVERIFY(slide);
    slide->setCurrentTime(slide->duration() / 4);
    const QImage early = option->grab().toImage();
    QVERIFY(early != off);
    QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(10, 10));
    slide->setCurrentTime(0);
    QCOMPARE(option->grab().toImage(), early);
    finishFades(m_settings.get());
    QCOMPARE(option->grab().toImage(), off);
}

// 圆钮像拉开一块布那样带着底色展开：它经过的地方盖上颜色，越往右越深，还没到的地方仍然是原来的底槽。按住时不变形。
void ControlsTest::switchPullsColorAlong()
{
    QFETCH(bool, isDark);
    FakeAppearance::current->changeSystem(isDark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    openSettingsPage("截图");
    QCheckBox *option = settingsOption("复制时也保存一份");
    const QPoint place(10, 10);
    const auto shown = [&] { return option->grab().toImage(); };
    // 底槽最左边和最右边，圆钮停在两头时也盖不住的地方。
    const auto ends = [&] {
        const QImage image = shown();
        const auto at = [&](int x) {
            return image.pixelColor(QPoint(x, option->height() / 2) * image.devicePixelRatio());
        };
        return std::pair(at(option->width() - 53), at(option->width() - 18));
    };
    const auto distance = [](const QColor &a, const QColor &b) {
        return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue());
    };
    const QImage off = shown();
    // 圆钮停在左边时，右边露出来的是底槽原来的颜色。左边有圆钮的阴影。
    const QColor track = ends().second;

    QTest::mousePress(option, Qt::LeftButton, {}, place);
    QCOMPARE(difference(shown(), off), "");
    QTest::mouseRelease(option, Qt::LeftButton, {}, place);
    auto *slide = runningAnimation(option, "stasisMotion");
    QVERIFY(slide);
    int before = distance(track, accentColor());
    for (const int percent : {15, 30, 45}) {
        slide->setCurrentTime(slide->duration() * percent / 100);
        const auto [left, right] = ends();
        QVERIFY(distance(left, accentColor()) < before);
        before = distance(left, accentColor());
        QCOMPARE(right, track);
    }
    finishFades(m_settings.get());
    QCOMPARE(ends().first, accentColor());
    // 右边有圆钮的阴影，稍微暗一点。
    QVERIFY(distance(ends().second, accentColor()) < 60);

    const QImage on = shown();
    QTest::mousePress(option, Qt::LeftButton, {}, place);
    QCOMPARE(difference(shown(), on), "");
    QTest::mouseRelease(option, Qt::LeftButton, {}, place);
    finishFades(m_settings.get());
    QCOMPARE(difference(shown(), off), "");
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
}

// 格式和外观各排成一行，选中的底色不同，下面写着选中的格式有什么特点。
void ControlsTest::choicesShareOneRow()
{
    openSettingsPage("截图");
    QCOMPARE(formatDetail(), "画面没有损失，哪里都能打开");
    const int y = choice("PNG")->mapTo(m_settings.get(), QPoint()).y();
    int right = 0;
    for (const QString &name : {"PNG", "WebP", "JPG", "AVIF"}) {
        const QPoint place = choice(name)->mapTo(m_settings.get(), QPoint());
        QCOMPARE(place.y(), y);
        QVERIFY(place.x() >= right);
        right = place.x() + choice(name)->width();
    }
    QWidget *row = choice("PNG")->parentWidget();
    const auto colorOf = [&](const QString &name) {
        return colorAt(row, choice(name)->geometry().topLeft() + QPoint(8, 8));
    };
    const QColor chosen = colorOf("PNG");
    const QColor other = colorOf("AVIF");
    QVERIFY(chosen != other);
    const QImage before = row->grab().toImage();
    QTest::mouseClick(choice("AVIF"), Qt::LeftButton);
    auto *slide = runningAnimation(row, "stasisMotion");
    QVERIFY(slide);
    slide->setCurrentTime(slide->duration() / 2);
    const QImage halfway = row->grab().toImage();
    QCOMPARE(colorOf("AVIF"), chosen);
    QVERIFY(halfway != before && halfway != row->grab().toImage());
    QCOMPARE(colorOf("PNG"), other);
    QCOMPARE(formatDetail(), "画面稍有损失，照片的文件最小，旧软件可能打不开");
    // 再打开时停在选好的一项上。
    openSettingsPage("截图");
    QCOMPARE(formatDetail(), "画面稍有损失，照片的文件最小，旧软件可能打不开");
    row = choice("PNG")->parentWidget();
    QCOMPARE(colorOf("AVIF"), chosen);
}

// 用方向键也能换，看得出焦点在哪里。
void ControlsTest::choicesFollowArrowKeys()
{
    openSettingsPage("通用");
    choice("跟随系统")->setFocus(Qt::TabFocusReason);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Right);
    QCOMPARE(chosenOption(), "浅色");
    QCOMPARE(QApplication::focusWidget(), choice("浅色"));
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Left);
    QCOMPARE(chosenOption(), "跟随系统");
}

// 数量的左边是减，右边是加，减到最小以后减号变淡。
void ControlsTest::numbersStepAtBothSides()
{
    openSettingsPage("截图");
    auto *days = m_settings->findChild<QSpinBox *>("archiveDays");
    QCOMPARE(days->value(), 7);
    const QPoint less(12, days->height() / 2);
    const QPoint more(days->width() - 12, days->height() / 2);
    QCursor::setPos(days->mapToGlobal(more));
    const QImage hovered = days->grab().toImage();
    QTest::mousePress(days, Qt::LeftButton, {}, more);
    QVERIFY(days->grab(QRect(more - QPoint(8, 8), QSize(16, 16))).toImage()
            != hovered.copy(
                QRect((more - QPoint(8, 8)) * hovered.devicePixelRatio(), QSize(16, 16) * hovered.devicePixelRatio())));
    QTest::mouseRelease(days, Qt::LeftButton, {}, more);
    QCOMPARE(days->value(), 8);
    const QImage usual = days->grab(QRect(0, 0, 26, days->height())).toImage();
    for (int i = 0; i < 9; ++i)
        QTest::mouseClick(days, Qt::LeftButton, {}, less);
    QCOMPARE(days->value(), 1);
    QCursor::setPos(m_settings->mapToGlobal(QPoint(1, 1)));
    QTRY_VERIFY(days->grab(QRect(0, 0, 26, days->height())).toImage() != usual);
}

// 滚动条浮在右边：可以拖，点它上下的空处翻页，鼠标在上面时颜色变深。
void ControlsTest::pageScrollsWithBar()
{
    openSettingsPage("截图");
    m_settings->resize(m_settings->width(), 400);
    const auto areas = m_settings->findChildren<QScrollArea *>();
    QScrollBar *bar =
        (*std::ranges::find_if(areas, [](const QScrollArea *each) { return each->isVisible(); }))->verticalScrollBar();
    QTRY_VERIFY(bar->isVisible() && bar->maximum() > 0);
    const int middle = bar->width() / 2;
    QCursor::setPos(m_settings->mapToGlobal(QPoint(1, 1)));
    const int usual = qGray(colorAt(bar, {middle, 14}).rgb());
    QCursor::setPos(bar->mapToGlobal(QPoint(middle, 14)));
    QTRY_VERIFY(qGray(colorAt(bar, {middle, 14}).rgb()) < usual);

    drag(bar, {middle, 14}, {middle, 54});
    const int dragged = bar->value();
    QVERIFY(dragged > 0 && dragged < bar->maximum());
    QTest::mouseClick(bar, Qt::LeftButton, {}, {middle, bar->height() - 3});
    QVERIFY(bar->value() > dragged);
    while (bar->value() > 0) {
        const int before = bar->value();
        QTest::mouseClick(bar, Qt::LeftButton, {}, {middle, 1});
        QVERIFY(bar->value() < before);
    }
}

// 保存的位置放不下时省略中间，窗口变宽以后显示得更多。
void ControlsTest::folderUsesFreeWidth()
{
    QTemporaryDir directory;
    const QString path =
        directory.filePath("放在很深的文件夹里面/每个文件夹的名字都写得很长/这样窗口窄的时候一行放不下");
    QVERIFY(QDir().mkpath(path));
    QSettings().setValue("recording/directory", path);
    openSettingsPage("录屏");
    const auto *label = m_settings->findChild<QLabel *>("recordingDirectory");
    QCOMPARE(label->toolTip(), QDir::toNativeSeparators(path));
    QVERIFY(label->text().contains(u'…'));
    QVERIFY(label->fontMetrics().horizontalAdvance(label->text()) <= label->width());
    m_settings->windowHandle()->resize(1600, m_settings->height());
    QTRY_COMPARE(label->text(), QDir::toNativeSeparators(path));
    m_settings->windowHandle()->resize(m_settings->minimumSizeHint().width(), m_settings->height());
    QTRY_VERIFY(label->text().contains(u'…'));
}

// 鼠标停在按钮上时底色加深，按下时更深，停用时不变。
void ControlsTest::buttonsReactToMouse()
{
    QCursor::setPos(0, 0);
    openSettingsPage("录屏");
    const auto buttons = m_settings->findChildren<QPushButton *>();
    QPushButton *button = *std::ranges::find_if(
        buttons, [](const QPushButton *each) { return each->isVisible() && each->text() == "更改…"; });
    const QPoint inside(8, 5);
    const int usual = qGray(colorAt(button, inside).rgb());
    QCursor::setPos(button->mapToGlobal(button->rect().center()));
    QTRY_VERIFY(qGray(colorAt(button, inside).rgb()) < usual);
    const int hovered = qGray(colorAt(button, inside).rgb());
    QTest::mousePress(button, Qt::LeftButton);
    QVERIFY(qGray(colorAt(button, inside).rgb()) < hovered);
    QTest::mouseMove(button, QPoint(-40, -40));
    QTest::mouseRelease(button, Qt::LeftButton, {}, QPoint(-40, -40));
    QCursor::setPos(0, 0);
    QTRY_COMPARE(qGray(colorAt(button, inside).rgb()), usual);
}

// 设置里能点的地方，鼠标移上去是手形。输入框里是文字光标，停用的控件和只给人看的内容上是箭头。
void ControlsTest::clickablePartsShowHand()
{
    // 鼠标移到 widget 里的 pos 以后，窗口显示的是哪种指针。
    const auto cursorAt = [](const QWidget *widget, const QPoint &pos) {
        QCursor::setPos(widget->mapToGlobal(pos));
        QCoreApplication::processEvents();
        return widget->window()->windowHandle()->cursor().shape();
    };
    QStringList wrong;
    const auto check = [&](const QWidget *widget, const QPoint &pos, Qt::CursorShape expected) {
        if (const Qt::CursorShape shape = cursorAt(widget, pos); shape != expected)
            wrong.append(QString("%1 %2：%3，应该是 %4")
                             .arg(widget->metaObject()->className(), widget->property("text").toString())
                             .arg(shape)
                             .arg(expected));
    };
    openSettings();
    const auto *menu = m_settings->findChild<QListWidget *>();
    for (int row = 0; row < menu->count(); ++row) {
        const QPoint item = menu->visualItemRect(menu->item(row)).center();
        check(menu->viewport(), item, Qt::PointingHandCursor);
        // 最后一项下面的空处点了没有反应。
        check(menu->viewport(), menu->viewport()->rect().bottomLeft() + QPoint(20, -5), Qt::ArrowCursor);
        QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, item);
        finishFades(m_settings.get());
        for (const QWidget *widget : m_settings->findChildren<QWidget *>()) {
            // 工具栏的预览不能操作。
            if (!widget->isVisible() || m_settings->findChild<QWidget *>("toolbarPreview")->isAncestorOf(widget))
                continue;
            for (QScrollArea *area : m_settings->findChildren<QScrollArea *>()) {
                if (area->isAncestorOf(widget))
                    area->ensureWidgetVisible(const_cast<QWidget *>(widget));
            }
            const QPoint center = widget->rect().center();
            const auto *label = qobject_cast<const QLabel *>(widget);
            if (qobject_cast<const QAbstractButton *>(widget) || qobject_cast<const QComboBox *>(widget)
                || qobject_cast<const QTabBar *>(widget)) {
                check(widget, center, widget->isEnabled() ? Qt::PointingHandCursor : Qt::ArrowCursor);
            } else if (qobject_cast<const QSpinBox *>(widget)) {
                check(widget, {12, center.y()}, Qt::PointingHandCursor);
                check(widget, {widget->width() - 12, center.y()}, Qt::PointingHandCursor);
            } else if (qobject_cast<const QLineEdit *>(widget)) {
                check(widget, center, Qt::IBeamCursor);
            } else if (label && !qobject_cast<const QAbstractButton *>(label->parentWidget())) {
                check(widget, center, label->text().contains("<a ") ? Qt::PointingHandCursor : Qt::ArrowCursor);
            }
        }
    }
    // 展开的列表，和改快捷键时才出现的按钮。
    openSettingsPage("通用");
    const QMenu *list = openList(m_settings->findChild<QComboBox *>("language"));
    QVERIFY(list);
    check(list, list->actionGeometry(list->actions().last()).center(), Qt::PointingHandCursor);
    openShortcuts();
    changeShortcut("箭头", Qt::Key_F5);
    startChanging("箭头");
    for (const char *name : {"restore", "clear"}) {
        const auto *button = shortcutRow("箭头")->findChild<QPushButton *>(name);
        QVERIFY2(button->isVisible(), name);
        check(button, button->rect().center(), Qt::PointingHandCursor);
    }
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join('\n')));
}

// 用 Tab 键移动时，控件四周画出强调色的框。用鼠标点的时候不画。
void ControlsTest::focusIsShown()
{
    openSettingsPage("截图");
    const auto hasRing = [](QWidget *widget) {
        finishFades(widget->window());
        const QImage shown = widget->grab().toImage();
        for (int x = 0; x < shown.width() / 2; ++x) {
            for (int y = 0; y < 4; ++y) {
                if (shown.pixelColor(x, y) == accentColor())
                    return true;
            }
        }
        return false;
    };
    QTest::mouseClick(m_settings.get(), Qt::LeftButton, {}, m_settings->rect().bottomLeft() + QPoint(3, -3));
    QSet<QByteArray> seen;
    for (int i = 0; i < 20; ++i) {
        QTest::keyClick(m_settings.get(), Qt::Key_Tab);
        QWidget *focused = QApplication::focusWidget();
        const QByteArray kind = qobject_cast<QPushButton *>(focused) ? "按钮"
            : qobject_cast<QCheckBox *>(focused)                     ? "开关"
            : qobject_cast<QRadioButton *>(focused)                  ? "选项"
            : qobject_cast<QSpinBox *>(focused)                      ? "数量"
                                                                     : "";
        if (kind.isEmpty())
            continue;
        seen.insert(kind);
        QVERIFY2(hasRing(focused), kind);
    }
    QCOMPARE(seen.size(), 4);

    openSettingsPage("通用");
    auto *language = m_settings->findChild<QComboBox *>("language");
    QVERIFY(!hasRing(language));
    for (int i = 0; i < 5 && !language->hasFocus(); ++i)
        QTest::keyClick(m_settings.get(), Qt::Key_Tab);
    QVERIFY(language->hasFocus());
    QVERIFY(hasRing(language));
}

// 主要的按钮是强调色，上面的文字看得清。
void ControlsTest::mainButtonStandsOut()
{
    QFETCH(bool, isDark);
    FakeAppearance::current->changeSystem(isDark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    m_session.reset();
    trim::showTrim({});
    const auto windows = QApplication::topLevelWidgets();
    QWidget *window = *std::ranges::find_if(
        windows, [](QWidget *each) { return each->isVisible() && qobject_cast<trim::TrimWindow *>(each); });
    const auto buttons = window->findChildren<QPushButton *>();
    QPushButton *button =
        *std::ranges::find_if(buttons, [](const QPushButton *each) { return each->isVisible() && each->isDefault(); });
    QCOMPARE(colorAt(button, {8, 5}), accentColor());
    const QImage shown = button->grab().toImage();
    int contrast = 0;
    for (int x = 0; x < shown.width(); ++x)
        contrast = std::max(contrast, qGray(shown.pixel(x, shown.height() / 2)) - qGray(accentColor().rgb()));
    QVERIFY(contrast > 120);
    window->close();
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
}

// 拼图窗口的设置很窄，选项用勾选框，勾上时填满强调色。
void ControlsTest::checkBoxesAreFilled()
{
    openCollage();
    const auto options = collage::collageWindow()->findChildren<QCheckBox *>();
    QCheckBox *option = *std::ranges::find_if(options, [](const QCheckBox *each) { return each->isChecked(); });
    const QPoint inside(4, option->height() / 2 - 5);
    QCOMPARE(colorAt(option, inside), accentColor());
    QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(10, option->height() / 2));
    QVERIFY(!option->isChecked());
    QVERIFY(colorAt(option, inside) != accentColor());
    // 用键盘移到勾选框上时有强调色的框。
    const QImage before = option->grab().toImage();
    QTest::keyClick(collage::collageWindow(), Qt::Key_Tab);
    QTest::keyClick(collage::collageWindow(), Qt::Key_Backtab);
    QCOMPARE(QApplication::focusWidget(), option);
    QVERIFY(option->grab().toImage() != before);
}

static const bool registered = registerTest<ControlsTest>();

#include "ControlsTest.moc"
