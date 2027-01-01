#include "support/Fixture.h"

#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QCursor>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QRadioButton>
#include <QSpinBox>

#include <cmath>

// 浅色和深色外观。
class AppearanceTest : public Fixture {
    Q_OBJECT

private slots:
    void panelsFollowAppearance();
    void openPanelsFollowAppearance();
    void accentIsAlwaysOurs();
    void selectionIsAlwaysOurs();
    void disabledIconsAreDim();
    void toolbarStyleCanBeClassic();
    void islandIsRoomyAndConcentric();
    void sliderHandleIsRound();
    void brightIconsAreThinner();
    void resizeHandlesAreRound();
};

// 截图时的面板和菜单在深色外观下是深色的，上面的图标、文字和控件仍然看得清。选了浅色时，系统是深色外观也不变。
void AppearanceTest::panelsFollowAppearance()
{
    struct Panel {
        QString name;
        QImage image;
        // 上面的图标、文字和控件各占的范围。
        QList<QRect> parts;
        // 其中的按钮和菜单里的图标。
        QList<QRect> icons;
    };
    std::vector<Panel> panels;
    const auto add = [&](const QString &name, QWidget *panel) {
        QVERIFY2(panel, qPrintable(name));
        finishFades(panel);
        QList<QRect> parts;
        QList<QRect> icons;
        for (const QWidget *widget : panel->findChildren<QWidget *>()) {
            const bool isIcon = qobject_cast<const QToolButton *>(widget) || widget->objectName() == "dragHandle";
            const bool isPart = isIcon || qobject_cast<const QLabel *>(widget)
                || qobject_cast<const QLineEdit *>(widget) || qobject_cast<const QTextEdit *>(widget)
                || qobject_cast<const QSlider *>(widget);
            if (!isPart || !widget->isVisible())
                continue;
            parts.append({widget->mapTo(panel, QPoint()), widget->size()});
            if (isIcon)
                icons.append(parts.last());
        }
        if (const auto *menu = qobject_cast<const QMenu *>(panel)) {
            for (QAction *action : menu->actions()) {
                const QRect item = menu->actionGeometry(action);
                // 左边是图标，右边是名称。
                icons.append(item.adjusted(0, 0, 30 - item.width(), 0));
                parts << icons.last() << item.adjusted(30, 0, 0, 0);
            }
        } else if (const auto *list = qobject_cast<const QListWidget *>(panel)) {
            for (int i = 0; i < std::min(list->count(), 5); ++i)
                parts.append(list->visualItemRect(list->item(i)).translated(list->viewport()->pos()));
        }
        panels.push_back({name, panel->grab().toImage(), parts, icons});
    };
    // 选色面板里要有最近用过的颜色。
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    typeColor("#8a2be2");
    const auto openAll = [&] {
        panels.clear();
        openWithSelection(qrFrame({{{300, 200}, "https://example.com"}}));
        // 鼠标离开工具栏，按钮不会显示成指着的样子。
        pointAt(m_overlay);
        QVERIFY(openQrCard({300, 200}));
        add("二维码", qrCard());
        add("工具栏", toolbar());
        for (QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
            if (!button->menu())
                continue;
            QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(button->width() - 5, button->height() / 2));
            QVERIFY(QTest::qWaitFor([&] { return button->menu()->isVisible(); }));
            add("工具菜单", button->menu());
            button->menu()->close();
            m_view->activateWindow();
        }
        QTest::keyClick(m_view, Qt::Key_T);
        QVERIFY(m_view->findChild<CaptureToolbar *>("delayMenu")->isVisible());
        add("延时截图", m_view->findChild<CaptureToolbar *>("delayMenu"));
        for (const ToolSpec &spec : toolSpecs()) {
            QVERIFY(openTool(spec));
            // 有的样式不能调粗细，滑杆和数值是停用的。
            for (qsizetype i = 0; i < spec.variants.size(); ++i) {
                if (spec.variants.size() > 1)
                    QTest::mouseClick(variantButtons()[i], Qt::LeftButton);
                add(spec.name() + spec.variants[i].name(), propertyBar());
            }
        }
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        runSmartMosaic();
        add("智能打码", propertyBar());
        QWidget *picker = openColorPicker();
        add("选色面板", picker);
        picker->findChild<QLineEdit *>()->clear();
        add("选色面板的提示", picker);
        picker->close();
        QVERIFY(openTool(toolSpec(Tool::Text)));
        pointAt(variantButtons()[0]);
        add("描边", outlineMenu());
        QTest::mouseClick(fontBox(), Qt::LeftButton);
        add("字体", fontList());
        typeKeys("zzqqzz");
        add("没有匹配的字体", fontList());

        const ScrollingPage page({5000, 5000});
        startLongCapture(page);
        add("长截图", scrollWindow("scrollPreview"));
        openRecorder();
        add("录屏", recordingBar());
        clickButton(recordingBar(), "开始录制");
        add("正在录屏", recordingBar());
        clickButton(recordingBar(), "暂停");
        add("暂停录屏", recordingBar());
    };
    openAll();
    if (QTest::currentTestFailed())
        return;
    const auto light = std::move(panels);

    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    chooseAppearance("浅色");
    // 离屏模式把鼠标的移动发给先打开的窗口，设置窗口开着时截图界面收不到。
    m_settings->close();
    openAll();
    QCOMPARE(panels.size(), light.size());
    QStringList problems;
    for (size_t i = 0; i < panels.size(); ++i) {
        if (const QString text = difference(panels[i].image, light[i].image); !text.isEmpty())
            problems.append(panels[i].name + "：" + text);
    }

    chooseAppearance("跟随系统");
    m_settings->close();
    openAll();
    QCOMPARE(panels.size(), light.size());
    // part 里各个像素的亮度，从暗到亮。不算输入框的边框。
    const auto shades = [](const QImage &image, const QRect &part) {
        QList<int> found;
        const QRect inside = part.adjusted(3, 3, -3, -3) & image.rect();
        for (int y = inside.top(); y <= inside.bottom(); ++y) {
            for (int x = inside.left(); x <= inside.right(); ++x)
                found.append(qGray(image.pixel(x, y)));
        }
        std::ranges::sort(found);
        return found;
    };
    for (size_t i = 0; i < panels.size(); ++i) {
        const auto &[name, image, parts, icons] = panels[i];
        // 边框里面、内容上面的空白。
        if (const int background = qGray(image.pixel(12, 2)); background > 70)
            problems.append(QString("%1的底色太亮：%2").arg(name).arg(background));
        QCOMPARE(parts.size(), light[i].parts.size());
        for (qsizetype j = 0; j < parts.size(); ++j) {
            const QList<int> now = shades(image, parts[j]);
            const QList<int> before = shades(light[i].image, light[i].parts[j]);
            const int contrast = now.last() - now.first();
            const int expected = before.last() - before.first();
            if (contrast < expected * 0.6)
                problems.append(QString("%1里第 %2 处看不清：最亮和最暗相差 %3，浅色时是 %4")
                                    .arg(name)
                                    .arg(j + 1)
                                    .arg(contrast)
                                    .arg(expected));
        }
        // 图标只换颜色，形状不变：线条占的像素差不多一样多。底色占了大半，线条是和它不在同一边的那些。
        // 边缘半透明的像素可能算进任何一边。
        const auto inked = [](const QList<int> &sorted) {
            const auto darker = std::ranges::upper_bound(sorted, (sorted.first() + sorted.last()) / 2) - sorted.begin();
            return std::min(darker, sorted.size() - darker);
        };
        for (qsizetype j = 0; j < icons.size(); ++j) {
            const QList<int> now = shades(image, icons[j]);
            const auto before = inked(shades(light[i].image, light[i].icons[j]));
            if (std::abs(before - inked(now)) > now.size() / 10)
                problems.append(QString("%1里第 %2 个图标变了样：%3 个像素，浅色时是 %4")
                                    .arg(name)
                                    .arg(j + 1)
                                    .arg(inked(now))
                                    .arg(before));
        }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join("；")));
}

// 贴图的工具栏可以一直开着，换外观时跟着变。
void AppearanceTest::openPanelsFollowAppearance()
{
    annotatePin(pinSelection(plainFrame(), QRect(300, 200, 200, 100)));
    QVERIFY(openTool(toolSpec(Tool::Text)));
    QCursor::setPos(QGuiApplication::primaryScreen()->geometry().bottomRight());
    const auto shot = [this] {
        finishFades(m_view);
        QCoreApplication::processEvents();
        // 只要面板自己，不带四个角外面的底色。
        return std::pair(ui::captureSnapshot(toolbar()).pixmap.toImage(),
                         ui::captureSnapshot(propertyBar()).pixmap.toImage());
    };
    const auto light = shot();
    // 浅色时面板是白色的。
    for (const QImage &image : {light.first, light.second})
        QCOMPARE(image.pixelColor(12, 2), QColor(Qt::white));
    chooseAppearance("深色");
    const auto dark = shot();
    for (const QImage &image : {dark.first, dark.second})
        QVERIFY(qGray(image.pixel(12, 2)) < 70);
    chooseAppearance("跟随系统");
    QVERIFY(shot() == light);
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    QVERIFY(shot() == dark);
}

// 强调色是程序自己的蓝色，浅色和深色外观各有一种，和用户在系统里选的无关。已经打开的窗口和面板换外观时也马上变。
void AppearanceTest::accentIsAlwaysOurs()
{
    annotatePin(pinSelection(plainFrame(), QRect(300, 200, 200, 100)));
    QVERIFY(openTool(toolSpec(Tool::Line)));
    auto *slider = propertyBar()->findChild<QSlider *>();
    slider->setValue(slider->maximum());
    chooseAppearance("跟随系统");
    auto *menu = m_settings->findChild<QListWidget *>();
    const auto check = [&] {
        finishFades();
        QCoreApplication::processEvents();
        const QRect chosen = menu->visualItemRect(menu->currentItem());
        QCOMPARE(menu->viewport()->grab().toImage().pixelColor(chosen.left() + 3, chosen.center().y()), accentColor());
        QVERIFY(sameColor(slider->grab().toImage().pixelColor(10, slider->height() / 2), accentColor()));
    };
    const auto choose = [&](const QString &name) {
        const auto choices = m_settings->findChildren<QRadioButton *>();
        QTest::mouseClick(*std::ranges::find(choices, name, &QRadioButton::text), Qt::LeftButton);
    };
    check();
    for (const Qt::ColorScheme system : {Qt::ColorScheme::Dark, Qt::ColorScheme::Light}) {
        FakeAppearance::current->changeSystem(system);
        check();
        for (const QString &name : {"深色", "浅色", "跟随系统"}) {
            choose(name);
            check();
        }
    }
}

// 输入框里选中的文字、菜单和下拉列表里选中的一项，底色是程序自己的强调色，上面是白色的文字，和系统的高亮色无关。
void AppearanceTest::selectionIsAlwaysOurs()
{
    QStringList problems;
    const auto check = [&](const QString &name, const QImage &image, const QRect &area) {
        const auto pixels = [&](const QRect &part, const auto &use) {
            for (int y = part.top(); y <= part.bottom(); ++y) {
                for (int x = part.left(); x <= part.right(); ++x)
                    use(QPoint(x, y));
            }
        };
        QRect filled;
        pixels(area & image.rect(), [&](const QPoint &pixel) {
            if (sameColor(image.pixelColor(pixel), accentColor()))
                filled |= QRect(pixel, QSize(1, 1));
        });
        int lightest = 0;
        pixels(filled, [&](const QPoint &pixel) { lightest = std::max(lightest, qGray(image.pixel(pixel))); });
        if (filled.isEmpty())
            problems.append(name + "里没有强调色的底色");
        else if (lightest < 230)
            problems.append(QString("%1里选中的文字不是白色，最亮的是 %2").arg(name).arg(lightest));
    };
    // 双击选中里面的数字或单词。输入框正在输入时四周有强调色的框，不算在内。
    const auto checkField = [&](const QString &name, QLineEdit *field) {
        doubleClick(field, field->inputMethodQuery(Qt::ImCursorRectangle).toRect().center() - QPoint(3, 0));
        QVERIFY2(!field->selectedText().isEmpty(), qPrintable(name));
        check(name, field->grab().toImage(), field->rect().adjusted(3, 3, -3, -3));
    };
    const auto checkMenu = [&](const QString &name, QMenu *menu) {
        QVERIFY2(menu->isVisible(), qPrintable(name));
        QTest::keyClick(menu, Qt::Key_Down);
        check(name, menu->grab().toImage(), menu->actionGeometry(menu->activeAction()));
        menu->close();
    };
    for (const QString &appearance : {"浅色", "深色"}) {
        chooseAppearance(appearance);
        openSettingsPage("截图");
        checkField(appearance + "设置窗口的数量", m_settings->findChild<QSpinBox *>()->findChild<QLineEdit *>());
        openSettingsPage("通用");
        auto *language = m_settings->findChild<QComboBox *>();
        QTest::mouseClick(language, Qt::LeftButton);
        QAbstractItemView *list = language->view();
        QVERIFY(QTest::qWaitFor([&] { return list->isVisible(); }));
        check(appearance + "设置窗口的下拉列表", list->viewport()->grab().toImage(),
              list->visualRect(list->currentIndex()));
        language->hidePopup();
        // 离屏模式把鼠标的移动发给先打开的窗口，设置窗口开着时截图界面收不到。
        m_settings->close();

        openCollage({solidPicture({200, 100}, Qt::red)});
        checkField(appearance + "拼图窗口的数字框", collageField("spacing"));
        delete collage::collageWindow();

        openWithSelection();
        QVERIFY(QTest::qWaitForWindowActive(m_overlay));
        checkField(appearance + "选区的尺寸", m_overlay->findChild<QLineEdit *>("selectionWidth"));
        auto *ratio = m_overlay->findChild<QToolButton *>("selectionRatio");
        QTest::mouseClick(ratio, Qt::LeftButton);
        checkMenu(appearance + "选区的比例", ratio->menu());
        QVERIFY(openTool(toolSpec(Tool::Rectangle)));
        checkField(appearance + "二级菜单的数字框", cornerRadiusInput());
        QWidget *picker = openColorPicker();
        checkField(appearance + "选色面板的输入框", picker->findChild<QLineEdit *>());
        picker->close();
        m_session.reset();

        PinnedImage *pin = pinSelection(plainFrame());
        QContextMenuEvent event(QContextMenuEvent::Mouse, pin->rect().center(), QCursor::pos());
        QApplication::sendEvent(pin, &event);
        checkMenu(appearance + "贴图的右键菜单", qobject_cast<QMenu *>(QApplication::activePopupWidget()));
        delete pin;
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join("；")));
}

// 还没有画东西时撤销按钮不可用，图标比可用时淡得多，但是还看得见。
void AppearanceTest::disabledIconsAreDim()
{
    // 按钮的图标和底色相差多少。
    const auto contrast = [this] {
        QToolButton *button = buttonIn(toolbar(), "撤销");
        const QImage image = button->grab().toImage();
        const int background = qGray(image.pixel(0, image.height() / 2));
        int most = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                most = std::max(most, std::abs(qGray(image.pixel(x, y)) - background));
        }
        return most;
    };
    for (const QString &appearance : {"浅色", "深色"}) {
        chooseAppearance(appearance);
        m_settings->close();
        openWithSelection(plainFrame());
        const int disabled = contrast();
        QVERIFY(openTool(toolSpec(Tool::Arrow)));
        drag(m_overlay, {200, 200}, {300, 250});
        pointAt(m_overlay);
        const int enabled = contrast();
        QVERIFY2(disabled > enabled * 0.3 && disabled < enabled * 0.65,
                 qPrintable(QString("%1：不可用时相差 %2，可用时 %3").arg(appearance).arg(disabled).arg(enabled)));
    }
}

// 截图时的面板默认是浮岛的样子：浅色时底色是白的，选中的工具是强调色的底加白色的图标，复制按钮带着文字。
// 在设置里换成经典就是以前的样子，已经打开的面板马上跟着变。
void AppearanceTest::toolbarStyleCanBeClassic()
{
    // 截图的工具栏上，复制按钮是不是带着文字。
    const auto copyHasText = [this] {
        m_settings->close();
        openWithSelection();
        const QToolButton *copy = buttonIn(toolbar(), "复制");
        return copy->width() > copy->height() * 3 / 2;
    };
    openSettingsPage("外观");
    QVERIFY(chosenOptions().contains("浮岛"));
    QVERIFY(copyHasText());

    annotatePin(pinSelection(plainFrame(), QRect(300, 200, 200, 100)));
    QVERIFY(openTool(toolSpec(Tool::Pen)));
    QCursor::setPos(QGuiApplication::primaryScreen()->geometry().bottomRight());
    struct Look {
        QColor background;
        QColor chosen;
        // 选中的按钮中间，也就是图标上，最亮的地方。
        int brightest = 0;
    };
    const auto look = [this] {
        finishFades(m_view);
        QCoreApplication::processEvents();
        const QImage button = buttonIn(toolbar(), "画笔")->grab().toImage();
        Look found{toolbar()->grab().toImage().pixelColor(12, 2), button.pixelColor(button.width() / 2, 2)};
        for (int y = 6; y < button.height() - 6; ++y) {
            for (int x = 6; x < button.width() - 6; ++x)
                found.brightest = std::max(found.brightest, qGray(button.pixel(x, y)));
        }
        return found;
    };
    // 图标是不是比按钮的底色亮得多。
    const auto hasBrightIcon = [](const Look &found) { return found.brightest - qGray(found.chosen.rgb()) > 100; };
    Look found = look();
    QCOMPARE(found.background, QColor(Qt::white));
    QVERIFY(sameColor(found.chosen, accentColor()));
    QVERIFY(hasBrightIcon(found));

    chooseOption("外观", "经典");
    found = look();
    QCOMPARE(found.background, QApplication::palette().color(QPalette::Window));
    QVERIFY(!sameColor(found.chosen, accentColor()));
    QVERIFY(!hasBrightIcon(found));

    chooseAppearance("深色");
    QVERIFY(!sameColor(look().chosen, accentColor()));
    chooseOption("外观", "浮岛");
    found = look();
    QVERIFY(qGray(found.background.rgb()) < 70);
    QVERIFY(sameColor(found.chosen, accentColor()));
    QVERIFY(hasBrightIcon(found));

    // 下次打开设置还是选好的样式，新打开的工具栏也是。
    chooseOption("外观", "经典");
    m_settings.reset();
    openSettingsPage("外观");
    QVERIFY(chosenOptions().contains("经典"));
    QVERIFY(!copyHasText());
}

// 图上左上角的圆角有多大。inside 给出一个像素有多少在圆角里面，从 0 到 1。
template <typename Inside> qreal cornerRadius(const QImage &image, Inside inside)
{
    // 圆角切掉的部分都在这个三角形里，按钮上的图标在它外面。
    constexpr int kCorner = 10;
    qreal cut = 0;
    for (int y = 0; y < kCorner; ++y) {
        for (int x = 0; x + y < kCorner; ++x)
            cut += 1 - std::clamp(qreal(inside(image.pixelColor(x, y))), 0.0, 1.0);
    }
    // 半径是 r 的圆角切掉的面积是 r²(1 - π/4)。
    return std::sqrt(cut / (1 - M_PI / 4));
}

// 浮岛样式比经典的宽松：工具栏高 40，按钮 30。面板和按钮的圆角同心，“复制”的字更大更粗，
// 二级菜单里选中的样式是淡淡的强调色。
void AppearanceTest::islandIsRoomyAndConcentric()
{
    const auto open = [this] {
        openWithSelection();
        QVERIFY(openTool(toolSpec(Tool::Arrow)));
        QCursor::setPos(QGuiApplication::primaryScreen()->geometry().bottomRight());
        finishFades(m_view);
        QCoreApplication::processEvents();
    };
    open();
    QCOMPARE(toolbar()->height(), 40);
    QCOMPARE(buttonIn(toolbar(), "文字")->size(), QSize(30, 30));

    // 带菜单的按钮宽一些，图标右边只有一个小折角。
    QToolButton *shapes = buttonIn(toolbar(), "矩形");
    QCOMPARE(shapes->size(), QSize(40, 30));
    const QImage shapesImage = shapes->grab().toImage();
    const QColor toolbarColor = shapesImage.pixelColor(shapes->width() / 2, 1);
    QRect arrow;
    int marks = 0;
    bool inkedBefore = false;
    for (int x = 25; x < shapes->width(); ++x) {
        bool inked = false;
        for (int y = 0; y < shapes->height(); ++y) {
            if (sameColor(shapesImage.pixelColor(x, y), toolbarColor))
                continue;
            inked = true;
            arrow |= QRect(x, y, 1, 1);
        }
        // 一列有墨、前一列没有，就是一个新的记号开始了。
        if (inked && !inkedBefore)
            ++marks;
        inkedBefore = inked;
    }
    QCOMPARE(marks, 1);
    QVERIFY2(arrow.width() <= 7 && arrow.height() <= 5, qPrintable(QString::number(arrow.width())));
    QVERIFY(qAbs(arrow.center().y() - shapes->rect().center().y()) <= 1);

    QToolButton *copy = buttonIn(toolbar(), "复制");
    QCOMPARE(copy->height(), 30);
    QCOMPARE(QFontInfo(copy->font()).pixelSize(), 13);
    QVERIFY(copy->font().weight() >= QFont::DemiBold);
    // 它的底色和前一个按钮隔开一点。
    const QImage bar = ui::captureSnapshot(toolbar()).pixmap.toImage();
    const QPoint copyLeft = copy->geometry().topLeft() + QPoint(0, copy->height() / 2);
    QCOMPARE(bar.pixelColor(copyLeft), QColor(Qt::white));
    QVERIFY(sameColor(bar.pixelColor(copyLeft + QPoint(4, 0)), ui::mixed(Qt::white, accentColor(), 0.12)));

    // 二级菜单最左边是选中的箭头样式。
    const QToolButton *chosen = nullptr;
    for (const QToolButton *button : propertyBar()->findChildren<QToolButton *>()) {
        if (button->isChecked())
            chosen = button;
    }
    QVERIFY(chosen);
    const int padding = chosen->x();
    QCOMPARE(chosen->y(), padding);
    const QImage panel = ui::captureSnapshot(propertyBar()).pixmap.toImage();
    const QImage button = panel.copy(chosen->geometry());
    const QColor tint = button.pixelColor(button.width() / 2, 1);
    QVERIFY(sameColor(tint, ui::mixed(Qt::white, accentColor(), 0.12)));
    const qreal outer = cornerRadius(panel, [](const QColor &color) { return color.alphaF(); });
    const qreal inner =
        cornerRadius(button, [&](const QColor &color) { return qreal(255 - color.red()) / (255 - tint.red()); });
    QVERIFY2(qAbs(outer - padding - inner) < 0.6,
             qPrintable(QStringLiteral("面板 %1，边距 %2，按钮 %3").arg(outer).arg(padding).arg(inner)));
    QVERIFY2(qAbs(outer - 13) < 0.6, qPrintable(QString::number(outer)));

    // 鼠标停在第二个色块上时底色的圆角，和色块到菜单上边的距离。
    const auto swatchCorner = [this] {
        QAbstractButton *swatch = colorButtons().at(1);
        pointAt(swatch);
        QCoreApplication::processEvents();
        const QImage image = ui::captureSnapshot(propertyBar()).pixmap.toImage();
        const QRect place(swatch->mapTo(propertyBar(), QPoint()), swatch->size());
        const int around = image.pixelColor(place.left() - 1, place.top()).red();
        const int pointed = image.pixelColor(place.center().x(), place.top() + 1).red();
        const qreal radius = cornerRadius(
            image.copy(place), [&](const QColor &color) { return qreal(around - color.red()) / (around - pointed); });
        return std::pair(radius, place.top());
    };
    // 色块离菜单的边比按钮远，圆角也跟着小，还是同心。
    const auto [swatchRadius, swatchGap] = swatchCorner();
    QVERIFY(swatchGap > padding);
    QVERIFY2(qAbs(outer - swatchGap - swatchRadius) < 0.7,
             qPrintable(QStringLiteral("色块 %1，边距 %2").arg(swatchRadius).arg(swatchGap)));

    // 经典样式还是原来的大小。
    openSettingsPage("外观");
    chooseOption("外观", "经典");
    m_settings->close();
    open();
    QCOMPARE(toolbar()->height(), 39);
    QCOMPARE(buttonIn(toolbar(), "文字")->size(), QSize(31, 31));
    QVERIFY2(qAbs(swatchCorner().first - 6) < 0.7, qPrintable(QString::number(swatchCorner().first)));
}

// 滑杆上的滑块是正圆的。
void AppearanceTest::sliderHandleIsRound()
{
    chooseAppearance("深色");
    m_settings->close();
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Line)));
    auto *slider = propertyBar()->findChild<QSlider *>();
    slider->setValue((slider->minimum() + slider->maximum()) / 2);
    finishFades(m_view);
    const QImage image = slider->grab().toImage();
    QRect handle;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qGray(image.pixel(x, y)) > 240)
                handle |= QRect(x, y, 1, 1);
        }
    }
    QVERIFY(handle.width() >= 12);
    QCOMPARE(handle.width(), handle.height());
    // 四个角是空的。
    for (const QPoint &corner : {handle.topLeft(), handle.topRight(), handle.bottomLeft(), handle.bottomRight()})
        QVERIFY(qGray(image.pixel(corner)) < 200);
}

// 深色的底上，浅色的线条看起来比实际粗，所以图标画得细一些，形状不变。
void AppearanceTest::brightIconsAreThinner()
{
    // 换成 appearance，画一笔，撤销按钮就可以用了。
    const auto prepare = [this](const QString &appearance) {
        chooseAppearance(appearance);
        m_settings->close();
        openWithSelection(plainFrame());
        QVERIFY(openTool(toolSpec(Tool::Arrow)));
        drag(m_overlay, {200, 200}, {300, 250});
        pointAt(m_overlay);
    };
    // 撤销按钮上图标的线条一共占多少，1 是一个完全盖住的像素。
    const auto ink = [this] {
        const QImage image = buttonIn(toolbar(), "撤销")->grab().toImage();
        const int background = qGray(image.pixel(1, image.height() / 2));
        int most = 0;
        qreal sum = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const int difference = std::abs(qGray(image.pixel(x, y)) - background);
                most = std::max(most, difference);
                sum += difference;
            }
        }
        return sum / most;
    };
    prepare("浅色");
    const qreal dark = ink();
    prepare("深色");
    const qreal bright = ink();
    QVERIFY2(bright > dark * 0.78 && bright < dark * 0.94,
             qPrintable(QString("深色外观下线条占 %1，浅色外观下占 %2").arg(bright).arg(dark)));
}

// 选区四周调整大小的点是圆的：白色的圆，外面一圈强调色。
void AppearanceTest::resizeHandlesAreRound()
{
    finishFades(m_overlay);
    const QImage image = m_overlay->grab().toImage();
    const QPoint corner = kSelection.topLeft();
    QCOMPARE(image.pixelColor(corner), QColor(Qt::white));
    // 方块的角上现在没有东西，和选区外面别的地方一样。
    for (const QPoint &offset : {QPoint(-4, -4), QPoint(3, -4), QPoint(-4, 3)})
        QCOMPARE(image.pixelColor(corner + offset), image.pixelColor(corner - QPoint(10, 10)));
}

static const bool registered = registerTest<AppearanceTest>();

#include "AppearanceTest.moc"
