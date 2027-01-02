#include "support/Fixture.h"
#include "support/VoiceOver.h"

#include "annotation/Style.h"
#include "ui/Colors.h"

#include <QApplication>
#include <QColorTransform>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QSettings>
#include <QSignalSpy>
#include <QStyleOptionToolButton>
#include <QWheelEvent>

// 二级菜单、颜色、粗细和画标注时的指针。
class StyleTest : public Fixture {
    Q_OBJECT

private slots:
    void savedStylesStayReadable();
    void panelsKeepShortcutsWorking();
    void panelsFitAfterSwitchingTools();
    void propertyBarIsEvenlyPadded();
    void panelGapsIgnoreClicks();
    void panelsShowArrowPointer();
    void controlsHaveNoHiddenMenus();
    void voiceOverCanChooseStyle();
    void defaultColorCanBeChosenAgain();
    void commonColorsAreListedInOrder();
    void typedColorIsExported();
    void colorCanBePickedFromGradient();
    void customColorsCanBeReused();
    void recentColorsAreLimited();
    void replacedColorCanBeFoundAgain();
    void wheelChangesWidth_data();
    void wheelChangesWidth();
    void drawingCursorShowsWidthAndColor();
    void shapesUseCrosshair();
    void cursorIsKeptWhileMoving();

private:
    // 选色面板里最近用过的颜色，从左到右。
    static QList<QAbstractButton *> recentColors(const QWidget *picker);
    static QStringList recentColorNames(const QWidget *picker);
};

void StyleTest::savedStylesStayReadable()
{
    // 用户的设置文件里存着工具名和样式序号。已有的行不能改名、删除或调换顺序，新样式只能加在后面。
    const QList<std::pair<QString, QStringList>> published{
        {"arrow", {":/icons/arrow.svg", ":/icons/arrow-tapered.svg"}},
        {"line", {":/icons/line.svg", ":/icons/line-wavy.svg"}},
        {"pen", {":/icons/pen.svg"}},
        {"highlighter", {":/icons/highlighter.svg"}},
        {"rectangle", {":/icons/rectangle.svg", ":/icons/rectangle-filled.svg"}},
        {"ellipse", {":/icons/ellipse.svg", ":/icons/ellipse-filled.svg"}},
        {"spotlight", {":/icons/rectangle.svg", ":/icons/ellipse.svg"}},
        {"mosaic", {":/icons/mosaic.svg", ":/icons/noise.svg", ":/icons/barcode.svg"}},
        {"text", {":/icons/text-outlined.svg", ":/icons/text-plain.svg"}},
        {"number",
         {":/icons/number-filled.svg", ":/icons/number-ringed.svg", ":/icons/number-outlined.svg",
          ":/icons/number-plain.svg", ":/icons/number-square.svg"}},
    };
    QCOMPARE(toolSpecs().size(), published.size());
    for (const auto &[key, icons] : published) {
        const auto spec = std::ranges::find(toolSpecs(), key, &ToolSpec::settingsKey);
        QVERIFY2(spec != toolSpecs().end(), qPrintable(key));
        QStringList actual;
        for (const ToolVariant &variant : spec->variants)
            actual.append(variant.icon);
        QCOMPARE(actual, icons);
    }

    QSettings settings;
    settings.setValue("annotation/line/color", "#00b42a");
    settings.setValue("annotation/line/width", 9);
    settings.setValue("annotation/line/variant", 1);
    settings.sync();
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Line)));
    QVERIFY(variantButtons()[1]->isChecked());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 9);
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {420, 260});
    QVERIFY(sameColor(mainColor(exported(), changedPixels(blank, exported())), QColor(0x00, 0xb4, 0x2a)));

    // 设置里的样式序号不存在时用默认样式。
    settings.setValue("annotation/line/variant", 9);
    settings.sync();
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Line)));
    QVERIFY(variantButtons()[0]->isChecked());
}

void StyleTest::panelsKeepShortcutsWorking()
{
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        for (QWidget *panel : QList<QWidget *>{toolbar(), propertyBar()}) {
            for (const auto *button : panel->findChildren<QToolButton *>()) {
                const QImage icon = button->icon().pixmap(20).toImage();
                QVERIFY2(!icon.isNull() && icon != QPixmap(icon.size()).toImage(), qPrintable(button->toolTip()));
            }
        }
        for (auto *button : propertyBar()->findChildren<QAbstractButton *>()) {
            QTest::mouseClick(button, Qt::LeftButton);
            if (QWidget *popup = QApplication::activePopupWidget())
                popup->close();
        }
        // 面板里的控件拿走键盘焦点后，Esc、回车、delete 就到不了截图窗口。滑杆只用方向键，点过才接收。
        for (const auto *widget : m_overlay->findChildren<QWidget *>()) {
            const auto expected = qobject_cast<const QSlider *>(widget) ? Qt::ClickFocus : Qt::NoFocus;
            if (widget->window() == m_overlay)
                QVERIFY2(widget->focusPolicy() == expected, widget->metaObject()->className());
        }
    }
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
    QVERIFY(previousAppRestored);
}

void StyleTest::panelsFitAfterSwitchingTools()
{
    // 打开画笔以后，点已有的标注是画新的一笔，所以最后再点选画笔画的。
    QList<ToolSpec> specs = toolSpecs();
    std::ranges::stable_partition(specs, [](const ToolSpec &spec) { return spec.tool != Tool::Pen; });
    // 每种工具画一个粗细不同的标注，上下排开。
    const auto start = [](int i) { return QPoint(200, 95 + i * 30); };
    for (int i = 0; i < specs.size(); ++i) {
        QVERIFY(openTool(specs[i]));
        propertyBar()->findChild<QSlider *>()->setValue(5 + i);
        draw(specs[i], start(i), start(i) + QPoint(200, 10));
    }
    QVERIFY(openTool(specs.first()));
    // 点选另一种标注时，二级菜单一直开着，原地换成另一种工具的按钮。宽度随内容变化，高度都一样。
    QSet<int> heights;
    for (int i = 0; i < specs.size(); ++i) {
        // 序号在松开鼠标的地方，其他标注从起点画到那里。
        const QPoint offset = specs[i].tool == Tool::Number ? QPoint(200, 10) : QPoint(100, 0);
        QTest::mouseClick(m_overlay, Qt::LeftButton, {}, start(i) + offset);
        // 没有主动显示的按钮在这之后才显示，菜单的尺寸要已经算上它们。
        QCoreApplication::processEvents();
        const auto *active = [&]() -> const ToolSpec * {
            for (const QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
                if (button->isChecked())
                    return &*std::ranges::find(specs, button->defaultAction()->text(), &ToolSpec::name);
            }
            return nullptr;
        }();
        QCOMPARE(active, &specs[i]);
        if (hasWidth(*active))
            QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 5 + i);
        QVERIFY(propertyBar()->isVisible());
        QCOMPARE(propertyBar()->size(), propertyBar()->sizeHint());
        heights.insert(propertyBar()->height());
        QCOMPARE(propertyBar()->geometry().right(), toolbar()->geometry().right());
        QVERIFY(m_overlay->rect().contains(propertyBar()->geometry()));
        QVERIFY(!propertyBar()->geometry().intersects(toolbar()->geometry()));
    }
    QCOMPARE(heights.size(), 1);
}

void StyleTest::propertyBarIsEvenlyPadded()
{
    // 菜单左右两边到第一个看得见的内容有多宽。边框和圆角附近不算。
    const auto visiblePadding = [](QWidget *panel) {
        finishFades(panel);
        const QImage image = panel->grab().toImage();
        const QRgb background = image.pixel(image.width() / 2, 3);
        const auto isBlank = [&](int x) {
            for (int y = 8; y < image.height() - 8; ++y) {
                if (!sameColor(image.pixelColor(x, y), QColor(background)))
                    return false;
            }
            return true;
        };
        int left = 2;
        while (isBlank(left))
            ++left;
        int right = 2;
        while (isBlank(image.width() - 1 - right))
            ++right;
        return std::pair(left, right);
    };
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        const auto [left, right] = visiblePadding(propertyBar());
        const QByteArray actual = QStringLiteral("%1：左 %2，右 %3").arg(spec.name()).arg(left).arg(right).toUtf8();
        // 滑杆两端画到哪里各种系统样式不同，可以差 1 像素。
        QVERIFY2(std::abs(right - 12) <= 1, actual);
        // 有样式按钮时，左边是按钮的底色，离边缘近一些。
        if (spec.variants.size() == 1)
            QVERIFY2(std::abs(left - right) <= 1, actual);
    }
}

void StyleTest::panelGapsIgnoreClicks()
{
    // 面板正中一行里不属于任何控件的位置：按钮之间的空白、分隔线和文字。
    const auto gaps = [](const QWidget *panel) {
        QList<QPoint> points;
        for (int x = 1; x < panel->width() - 1; ++x) {
            const QPoint point(x, panel->height() / 2);
            const QWidget *child = panel->childAt(point);
            if (!qobject_cast<const QAbstractButton *>(child) && !qobject_cast<const QSlider *>(child)
                && !qobject_cast<const QLineEdit *>(child))
                points.append(point);
        }
        return points;
    };
    // 选了工具时，点空白处不会取消选中，从空白处拖到截图上也不会画出标注。
    openShape(Tool::Rectangle, kOutlined);
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage selected = shown();
    const QImage drawn = exported();
    for (QWidget *panel : QList<QWidget *>{propertyBar(), toolbar()}) {
        const QList<QPoint> points = gaps(panel);
        QVERIFY(points.size() > 10);
        for (const QPoint &point : points)
            QTest::mouseClick(panel, Qt::LeftButton, {}, point);
        QCOMPARE(shown(), selected);
        drag(panel, points.first(), panel->mapFrom(m_overlay, QPoint(300, 200)));
        QCOMPARE(exported(), drawn);
    }
    // 在空白处滚动滚轮仍然可以调粗细。
    auto *slider = propertyBar()->findChild<QSlider *>();
    const int width = slider->value();
    QTest::wheelEvent(m_overlay->windowHandle(), propertyBar()->mapTo(m_overlay, gaps(propertyBar()).first()),
                      {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(slider->value(), width + 1);

    // 没选工具时，点空白处不会清除选区。
    open({plainFrame()});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage untouched = shown();
    for (const QPoint &point : gaps(toolbar()))
        QTest::mouseClick(toolbar(), Qt::LeftButton, {}, point);
    QCOMPARE(shown(), untouched);

    // 工具栏放在选区里面时，双击空白处不会复制。
    open({plainFrame()});
    drag(m_overlay, {1, 0}, {kScreenSize.width(), kScreenSize.height()});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    doubleClick(toolbar(), gaps(toolbar()).first());
    QCOMPARE(finished.count(), 0);
}

// 鼠标在面板上时弹出菜单，指针仍是箭头。
void StyleTest::panelsShowArrowPointer()
{
    QWindow *window = m_overlay->windowHandle();
    // 用户看到的指针。面板上的控件没有自己的窗口，它们的指针由 Qt 设在截图窗口上。
    const auto pointer = [&] { return window->cursor().shape(); };
    // 像系统那样把鼠标的移动交给窗口，由窗口找到鼠标下面的控件。
    const auto moveTo = [&](const QPoint &pos) { QTest::mouseMove(window, pos); };
    // 菜单弹出时，macOS 告诉程序鼠标离开了截图窗口。
    const auto leave = [&] {
        QWindowSystemInterface::handleLeaveEvent<QWindowSystemInterface::SynchronousDelivery>(window);
    };
    // 从图片移到面板上的每个按钮、输入框和空白处，再弹出菜单。返回指针不对的地方，没有时为空。
    const auto wrongPlaces = [&] {
        QStringList wrong;
        for (const QWidget *panel : QList<QWidget *>{toolbar(), propertyBar()}) {
            if (!panel->isVisible())
                continue;
            QList<QPoint> places{panel->geometry().topLeft() + QPoint(2, 2)};
            for (const QWidget *control : panel->findChildren<QWidget *>()) {
                const QPoint center = control->mapTo(m_overlay, control->rect().center());
                if (control->isVisible() && m_overlay->childAt(center) == control)
                    places.append(center);
            }
            for (const QPoint &place : places) {
                moveTo({200, 150});
                const bool imageHasOwnPointer = pointer() != Qt::ArrowCursor;
                moveTo(place);
                leave();
                if (!imageHasOwnPointer || pointer() != Qt::ArrowCursor)
                    wrong.append(QStringLiteral("%1,%2").arg(place.x()).arg(place.y()));
            }
        }
        return wrong.join(u' ');
    };

    QCOMPARE(wrongPlaces(), QString());
    for (const ToolSpec &spec : toolSpecs()) {
        const auto name = qPrintable(spec.name());
        // 鼠标停在刚点过的工具栏上。
        pointAt(toolbar());
        QVERIFY2(openTool(spec), name);
        // 从下拉菜单选的工具，菜单关闭后系统会告诉程序鼠标回到了工具栏上。
        QCoreApplication::processEvents();
        QVERIFY2(m_overlay->cursor().shape() == Qt::ArrowCursor, name);
        const QString wrong = wrongPlaces();
        QVERIFY2(wrong.isEmpty(), qPrintable(spec.name() + u' ' + wrong));
    }

    // 点工具栏上的下拉箭头。
    closeTool();
    for (QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (!button->menu())
            continue;
        QStyleOptionToolButton option;
        option.initFrom(button);
        option.features = QStyleOptionToolButton::MenuButtonPopup;
        option.subControls = QStyle::SC_ToolButton | QStyle::SC_ToolButtonMenu;
        const QRect arrow =
            button->style()->subControlRect(QStyle::CC_ToolButton, &option, QStyle::SC_ToolButtonMenu, button);
        const QPoint place = button->mapTo(m_overlay, arrow.center());
        moveTo({200, 150});
        moveTo(place);
        QTest::mouseClick(window, Qt::LeftButton, {}, place);
        QVERIFY(button->menu()->isVisible());
        leave();
        QCOMPARE(pointer(), Qt::ArrowCursor);
        button->menu()->close();
    }
}

// 控件自带的右键菜单会被截图窗口盖住：看不见，却接走之后的点击和按键。
void StyleTest::controlsHaveNoHiddenMenus()
{
    // 像系统那样把右键交给 window：先移到 pos，再按下和松开。QTest 直接发给控件的点击不会带出右键菜单。
    const auto rightClick = [](const QWidget *window, const QPoint &pos) {
        QTest::mouseMove(window->windowHandle(), pos);
        QTest::mouseClick(window->windowHandle(), Qt::RightButton, {}, pos);
    };
    // 在 window 里每个点得到的控件上点右键，返回弹出了菜单的控件，没有时为空。
    const auto menusIn = [&](const QWidget *window) {
        QList<QPointer<QWidget>> controls;
        for (QWidget *control : window->findChildren<QWidget *>())
            controls.append(control);
        QStringList opened;
        for (const QPointer<QWidget> &control : controls) {
            // 前面的点击可能收起了它所在的面板。
            if (!control || !control->isVisible() || control->window() != window)
                continue;
            const QPoint center = control->mapTo(window, control->rect().center());
            if (window->childAt(center) != control)
                continue;
            rightClick(window, center);
            if (QWidget *menu = QApplication::activePopupWidget(); menu && menu != window) {
                menu->close();
                opened.append(QString("%1 %2").arg(control->metaObject()->className(), control->objectName()));
            }
        }
        return opened.join("、");
    };
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY2(openTool(spec), qPrintable(spec.name()));
        for (int variant = 0; variant < spec.variants.size(); ++variant) {
            variantButtons()[variant]->click();
            QCOMPARE(menusIn(m_overlay), QString());
        }
    }
    // 选色面板是从二级菜单弹出的另一个窗口。
    QWidget *picker = openColorPicker();
    QCOMPARE(menusIn(picker), QString());
    QVERIFY(picker->isVisible());
    picker->close();

    // 在输入框上点过右键，接下来的第一次点击就起作用。
    openShape(Tool::Rectangle, kOutlined);
    rightClick(m_overlay, cornerRadiusInput()->mapTo(m_overlay, cornerRadiusInput()->rect().center()));
    QTest::mouseClick(m_overlay->windowHandle(), Qt::LeftButton, {},
                      variantButtons()[kFilled]->mapTo(m_overlay, variantButtons()[kFilled]->rect().center()));
    QVERIFY(variantButtons()[kFilled]->isChecked());

    // 贴图上也一样，只有点图片才弹出贴图的菜单。
    PinnedImage *pin = pinSelection(plainFrame());
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QCOMPARE(menusIn(pin), QString());
    rightClick(pin, pin->rect().center());
    QVERIFY(qobject_cast<QMenu *>(QApplication::activePopupWidget()));
    QApplication::activePopupWidget()->close();
}

// 旁白切换按钮时不经过鼠标点击，也要马上生效。
void StyleTest::voiceOverCanChooseStyle()
{
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    const QImage blank = exported();
    toggleByVoiceOver(variantButtons()[kFilled]);
    drag(m_overlay, {200, 150}, {300, 250});
    const QPoint center = (QPointF(250, 200) - kSelection.topLeft()).toPoint() * kScale;
    QVERIFY(exported().pixelColor(center) != blank.pixelColor(center));

    closeTool();
    const auto brush = [this] { return propertyBar()->findChild<QToolButton *>("brush"); };
    toggleByVoiceOver(toolbar(), "马赛克");
    toggleByVoiceOver(brush());
    // 画笔才能调粗细。
    const auto isBrush = [this] {
        return std::ranges::any_of(propertyBar()->findChildren<QLabel *>(),
                                   [](const QLabel *label) { return label->isVisible() && label->text() == "粗细"; });
    };
    QVERIFY(isBrush());
    // 换到别的工具再回来，还是画笔。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(isBrush() && brush()->isChecked());
    toggleByVoiceOver(propertyBar()->findChild<QToolButton *>("rectangle"));
    QVERIFY(!isBrush() && !brush()->isChecked());
}

void StyleTest::defaultColorCanBeChosenAgain()
{
    const QImage blank = exported();
    for (const ToolSpec &spec : toolSpecs()) {
        if (!spec.hasColor)
            continue;
        QVERIFY(openTool(spec));
        for (const auto &[button, expected] :
             {std::pair(1, QColor("#e77412")), std::pair(0, spec.defaultStyle.color)}) {
            QTest::mouseClick(colorButtons()[button], Qt::LeftButton);
            QCOMPARE(colorButtons()[button]->toolTip(), expected.name());
            draw(spec, {200, 150}, {420, 260});
            const QColor color = mainColor(exported(), changedPixels(blank, exported()));
            QVERIFY2(sameColor(color, expected), qPrintable("导出的颜色是 " + color.name()));
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
        }
    }
}

void StyleTest::commonColorsAreListedInOrder()
{
    // 灰色的画面，黑色和白色都看得出来。
    open({makeFrame({}, [](int, int) { return qRgb(128, 128, 128); })});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    // 依次是红、橙、绿、蓝、白、黑，最后是自定义颜色，默认是红色。荧光笔默认是黄色，没有红、白和黑。
    const QStringList common{"#e43c3b", "#e77412", "#25a351", "#2a76f1", "#ffffff", "#000000"};
    for (const ToolSpec &spec : toolSpecs()) {
        if (!spec.hasColor)
            continue;
        QVERIFY(openTool(spec));
        QStringList listed;
        for (const QAbstractButton *button : colorButtons())
            listed.append(button->toolTip());
        QCOMPARE(listed,
                 (spec.tool == Tool::Highlighter ? QStringList{"#ffff00"} + common.sliced(1, 3) : common)
                     + QStringList{"自定义颜色"});
        QCOMPARE(spec.defaultStyle.color.name(), listed.first());
        // 色块的数量变了，菜单的大小跟着变。
        QCOMPARE(propertyBar()->size(), propertyBar()->sizeHint());
    }

    QVERIFY(openTool(toolSpec(Tool::Line)));
    const QImage blank = exported();
    for (int i = 0; i < common.size(); ++i) {
        QTest::mouseClick(colorButtons()[i], Qt::LeftButton);
        drag(m_overlay, {200, 150}, {420, 260});
        const QColor color = mainColor(exported(), changedPixels(blank, exported()));
        QVERIFY2(sameColor(color, QColor(common[i])), qPrintable("导出的颜色是 " + color.name()));
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void StyleTest::typedColorIsExported()
{
    QVERIFY(openTool(toolSpecs().first()));
    const QImage blank = exported();
    QWidget *picker = openColorPicker();
    QVERIFY(picker);
    auto *input = picker->findChild<QLineEdit *>();
    // 认不出的内容不改颜色，面板留着让用户改。
    input->setText("300, 0, 0");
    QTest::keyClick(input, Qt::Key_Return);
    QVERIFY(picker->isVisible());
    QVERIFY(input->property("invalid").toBool());
    QTest::keyClick(input, Qt::Key_End);
    QTest::keyClicks(input, "0");
    QVERIFY(!input->property("invalid").toBool());
    input->setText("#00b42a");
    QTest::keyClick(input, Qt::Key_Return);
    QVERIFY(!picker->isVisible());
    openColorPicker();
    QCOMPARE(input->text(), "#00b42a");
    input->setText("rgb(22, 93, 200)");
    QTest::keyClick(input, Qt::Key_Return);
    QVERIFY(!picker->isVisible());

    drag(m_overlay, {200, 150}, {420, 260});
    const QColor color = mainColor(exported(), changedPixels(blank, exported()));
    QVERIFY2(sameColor(color, QColor(22, 93, 200)), qPrintable("导出的颜色是 " + color.name()));
}

void StyleTest::colorCanBePickedFromGradient()
{
    // 截图窗口的底边贴着屏幕底边，面板要弹到按钮上方。
    const int screenHeight = QGuiApplication::primaryScreen()->geometry().height();
    open({plainFrame({0, screenHeight - kScreenSize.height()})});
    drag(m_overlay, {100, 200}, {600, 500});
    QVERIFY(openTool(toolSpecs().first()));
    QWidget *picker = openColorPicker();
    QVERIFY(picker);
    QVERIFY(QGuiApplication::primaryScreen()->geometry().contains(picker->geometry()));

    // 渐变区域从上到下依次是饱和度和明度、色相。
    auto *input = picker->findChild<QLineEdit *>();
    QList<QWidget *> gradients = input->parentWidget()->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    gradients.removeIf([](const QWidget *widget) { return !widget->isVisible(); });
    gradients.removeOne(input);
    QCOMPARE(gradients.size(), 2);
    QWidget *field = gradients[0];
    QWidget *hueBar = gradients[1];
    const auto toDisplay = ui::fromSRgb(QColorSpace::DisplayP3);

    // 拖到右上角是最鲜艳的颜色，色相条正中是青色。
    QTest::mousePress(field, Qt::LeftButton, {}, field->rect().center());
    QTest::mouseMove(field, field->rect().topRight());
    QMouseEvent move(QEvent::MouseMove, field->rect().topRight(), field->mapToGlobal(field->rect().topRight()),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(field, &move);
    QTest::mouseRelease(field, Qt::LeftButton, {}, field->rect().topRight());
    QTest::mouseClick(hueBar, Qt::LeftButton, {}, {hueBar->width() / 2, hueBar->height() / 2});
    const QColor picked(input->text());
    QVERIFY2(sameColor(picked, QColor(0, 255, 255)), qPrintable(picked.name()));
    // 灰色没有色相，色相条留在原处，再拖到最鲜艳时还是青色。
    input->setText("#808080");
    QTest::keyClick(input, Qt::Key_Return);
    openColorPicker();
    QTest::mouseClick(field, Qt::LeftButton, {}, field->rect().topRight());
    QCOMPARE(input->text(), picked.name());

    // 面板上看到的颜色和选中的一样。
    const QImage shown = hueBar->grab().toImage();
    QVERIFY(sameColor(shown.pixelColor(shown.rect().center()), toDisplay.map(picked)));
    const QImage shades = field->grab().toImage();
    const QColor half = QColor::fromHsvF(0.5f, 0.5f, 0.5f);
    QVERIFY(sameColor(shades.pixelColor(shades.rect().center()), toDisplay.map(half)));
    picker->close();

    // 不在常用色里的颜色显示在最右边的按钮中间，按钮在鼠标下面时有底色。
    auto *custom = colorButtons().last();
    const QImage normal = custom->grab().toImage();
    QVERIFY(sameColor(normal.pixelColor(normal.rect().center()), toDisplay.map(picked)));
    custom->setAttribute(Qt::WA_UnderMouse);
    QVERIFY(custom->grab().toImage().pixelColor(2, 12) != normal.pixelColor(2, 12));
}

// 用过的自定义颜色列在选色面板下面，点一下就能再用。
void StyleTest::customColorsCanBeReused()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    // 没有用过时，面板里不留空位。
    QWidget *picker = openColorPicker();
    const QSize empty = picker->size();
    QCOMPARE(recentColorNames(picker), QStringList());
    picker->close();
    typeColor("#8a2be2");
    // 第一次列出时，面板马上变高，新的一行完整显示。
    openColorPicker();
    QCOMPARE(recentColorNames(picker), QStringList{"#8a2be2"});
    QVERIFY(picker->height() > empty.height());
    QCOMPARE(picker->width(), empty.width());
    const auto isShownWhole = [&](const QWidget *widget) {
        return widget->isVisible()
            && picker->rect().contains(QRect(widget->mapTo(picker, QPoint()), widget->minimumSizeHint()));
    };
    QVERIFY(isShownWhole(recentColors(picker).first()));
    QVERIFY(isShownWhole(picker->findChild<QLineEdit *>()));
    QVERIFY(isShownWhole(picker->findChild<QLabel *>()));
    picker->close();
    // 常用色在二级菜单里就能点到，不用列出。
    typeColor("#25a351");
    // 在渐变里挑颜色时经过很多种，只列出最后停下的。
    picker = openColorPicker();
    QCOMPARE(recentColorNames(picker), QStringList{"#8a2be2"});
    auto *input = picker->findChild<QLineEdit *>();
    QWidget *field = input->parentWidget()->findChildren<QWidget *>(Qt::FindDirectChildrenOnly).first();
    for (int x = 40; x <= 160; x += 30)
        QTest::mouseClick(field, Qt::LeftButton, {}, {x, 50});
    const QString picked = input->text();
    picker->close();

    // 所有工具共用，最近用的在最前面。
    QVERIFY(openTool(toolSpec(Tool::Line)));
    picker = openColorPicker();
    QCOMPARE(recentColorNames(picker), (QStringList{picked, "#8a2be2"}));
    QAbstractButton *violet = recentColors(picker)[1];
    const QImage shown = violet->grab().toImage();
    const auto toDisplay = ui::fromSRgb(QColorSpace::DisplayP3);
    QVERIFY(sameColor(shown.pixelColor(shown.rect().center()), toDisplay.map(QColor("#8a2be2"))));
    QTest::mouseClick(violet, Qt::LeftButton);
    QVERIFY(!picker->isVisible());
    drag(m_overlay, {200, 150}, {420, 260});
    const QColor color = mainColor(exported(), changedPixels(blank, exported()));
    QVERIFY2(sameColor(color, QColor("#8a2be2")), qPrintable("导出的颜色是 " + color.name()));

    // 文字的描边也用同一份，刚才点的排到了最前面。
    QVERIFY(openTool(toolSpec(Tool::Text)));
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    picker = openColorPicker(outlineMenu());
    QCOMPARE(recentColorNames(picker), (QStringList{"#8a2be2", picked}));
    picker->close();

    // 下次截图还在。
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QCOMPARE(recentColorNames(openColorPicker()), (QStringList{"#8a2be2", picked}));
}

void StyleTest::recentColorsAreLimited()
{
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    QWidget *picker = openColorPicker();
    const int width = picker->width();
    picker->close();
    QStringList expected;
    for (int i = 1; i <= 9; ++i) {
        const QString color = QColor(i * 20, 60, 120).name();
        typeColor(color);
        expected.prepend(color);
    }
    // 只留最近的 8 种，刚好排成一行，面板不变宽。
    expected.removeLast();
    openColorPicker();
    QCOMPARE(recentColorNames(picker), expected);
    QCOMPARE(picker->width(), width);
    const QList<QAbstractButton *> buttons = recentColors(picker);
    for (const QAbstractButton *button : buttons) {
        QCOMPARE(button->mapTo(picker, QPoint()).y(), buttons.first()->mapTo(picker, QPoint()).y());
        QVERIFY(picker->rect().contains(QRect(button->mapTo(picker, QPoint()), button->size())));
    }
    picker->close();
    // 再用一次已经列出的，只换位置，不重复列出。
    typeColor(expected[5]);
    expected.move(5, 0);
    openColorPicker();
    QCOMPARE(recentColorNames(picker), expected);
}

// 上次截图留下的自定义颜色，换成别的以后还能找回来。
void StyleTest::replacedColorCanBeFoundAgain()
{
    QSettings().setValue("annotation/arrow/color", "#123456");
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    typeColor("#654321");
    QCOMPARE(recentColorNames(openColorPicker()), (QStringList{"#654321", "#123456"}));
}

QList<QAbstractButton *> StyleTest::recentColors(const QWidget *picker)
{
    QList<QAbstractButton *> buttons = picker->findChildren<QAbstractButton *>();
    std::ranges::sort(buttons, {}, &QWidget::x);
    return buttons;
}

QStringList StyleTest::recentColorNames(const QWidget *picker)
{
    QStringList names;
    for (const QAbstractButton *button : recentColors(picker))
        names.append(button->toolTip());
    return names;
}

void StyleTest::wheelChangesWidth_data()
{
    QTest::addColumn<int>("pixels");
    QTest::addColumn<int>("angle");
    QTest::addColumn<Qt::ScrollPhase>("phase");
    QTest::addColumn<bool>("inverted");
    QTest::addColumn<int>("change");
    QTest::newRow("鼠标滚轮一格") << 0 << 120 << Qt::NoScrollPhase << false << 1;
    QTest::newRow("鼠标滚轮，自然滚动") << 0 << -120 << Qt::NoScrollPhase << true << 1;
    QTest::newRow("触摸板") << -30 << -240 << Qt::ScrollUpdate << false << -3;
    QTest::newRow("触摸板，自然滚动") << -30 << -240 << Qt::ScrollUpdate << true << 3;
    QTest::newRow("触摸板惯性") << 30 << 240 << Qt::ScrollMomentum << false << 0;
}

void StyleTest::wheelChangesWidth()
{
    QFETCH(int, pixels);
    QFETCH(int, angle);
    QFETCH(Qt::ScrollPhase, phase);
    QFETCH(bool, inverted);
    QFETCH(int, change);
    const QPointF pos = kSelection.center();
    for (const ToolSpec &spec : toolSpecs()) {
        if (!hasWidth(spec))
            continue;
        QVERIFY(openTool(spec));
        const auto *slider = propertyBar()->findChild<QSlider *>();
        const int before = slider->value();
        QWheelEvent event(pos, m_overlay->mapToGlobal(pos), {0, pixels}, {0, angle}, Qt::NoButton, Qt::NoModifier,
                          phase, inverted);
        QApplication::sendEvent(m_overlay, &event);
        QCOMPARE(slider->value() - before, change);
    }
}

void StyleTest::drawingCursorShowsWidthAndColor()
{
    const QPoint blank(200, 150);
    const auto scroll = [&](int steps) {
        QWheelEvent event(blank, m_overlay->mapToGlobal(blank), {}, {0, steps * QWheelEvent::DefaultDeltasPerStep},
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(m_overlay, &event);
    };
    const auto toDisplay = ui::fromSRgb(QColorSpace::DisplayP3);
    // 从鼠标所在的点向左右两边数颜色是 color 的像素，得到圆点的直径。圆点可能是半透明的。
    const auto showsDot = [&](const ToolSpec &spec, int width, const QColor &color) {
        const QImage screen = shownWithCursor(blank);
        const QColor below = shown().pixelColor(blank * kScale);
        const QColor above = toDisplay.map(color);
        const auto mix = [&](int from, int to) { return qRound(from + (to - from) * spec.cursorDotOpacity); };
        const QColor expected(mix(below.red(), above.red()), mix(below.green(), above.green()),
                              mix(below.blue(), above.blue()));
        const QPoint center = blank * kScale;
        int count = 0;
        for (const int step : {-1, 1}) {
            QPoint pixel = center - QPoint(step < 0 ? 1 : 0, 0);
            for (; sameColor(screen.pixelColor(pixel), expected); pixel.rx() += step)
                ++count;
        }
        // 圆点边缘有抗锯齿，两边各可能少算一个物理像素。
        const int missing = width * kScale - count;
        return missing >= 0 && missing <= 2;
    };

    const QImage withoutCursor = shown();
    for (const ToolSpec &spec : toolSpecs()) {
        if (isShape(spec.tool) || isPlacedByClick(spec.tool))
            continue;
        const QColor color = spec.defaultStyle.color;
        const int width = spec.defaultStyle.width;
        QVERIFY(openTool(spec));
        QTest::mouseMove(m_overlay, blank);
        QVERIFY2(showsDot(spec, width, color), qPrintable(spec.name()));
        // 系统按图片的色彩空间显示指针，要和截图画面一致，否则颜色会有偏差。
        QCOMPARE(m_overlay->cursor().pixmap().toImage().colorSpace(), QColorSpace(QColorSpace::DisplayP3));

        // 圆点的上下左右各有一条短线。
        const QImage after = shownWithCursor(blank);
        const int dotEdge = (width / 2 + 1) * kScale;
        for (int quarter = 0; quarter < 4; ++quarter) {
            const QRect right(dotEdge, -3, 12 * kScale, 6);
            const QRect strip = QTransform().rotate(90 * quarter).mapRect(right).translated(blank * kScale);
            QVERIFY2(after.copy(strip) != withoutCursor.copy(strip), qPrintable(spec.name()));
        }

        // 鼠标停着不动时滚动滚轮，圆点跟着变。
        scroll(3);
        QVERIFY2(showsDot(spec, width + 3, color), qPrintable(spec.name()));

        // 在二级菜单里改了样式，鼠标回到截图上时已经是新的。
        QTest::mouseClick(colorButtons()[2], Qt::LeftButton);
        propertyBar()->findChild<QSlider *>()->setValue(annotation::kMaxWidth);
        QTest::mouseMove(m_overlay, blank);
        const QColor green("#25a351");
        QVERIFY2(showsDot(spec, annotation::kMaxWidth, green), qPrintable(spec.name()));

        // 正在画的时候只有四条短线跟着鼠标，中间没有圆点，按住 Shift、线条不经过鼠标时也一样。
        const QPoint end = blank + QPoint(150, 40);
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, blank);
        QTest::mouseMove(m_overlay, end);
        propertyBar()->findChild<QSlider *>()->setValue(10);
        const auto showsOnlyLines = [&] {
            const QImage without = shown();
            const QImage with = shownWithCursor(end);
            const QRect dot((end - QPoint(6, 6)) * kScale, QSize(12, 12) * kScale);
            const QRect above((end - QPoint(2, 16)) * kScale, QSize(4, 8) * kScale);
            return with.copy(dot) == without.copy(dot) && with.copy(above) != without.copy(above);
        };
        QVERIFY2(showsOnlyLines(), qPrintable(spec.name()));
        QTest::keyPress(m_overlay, Qt::Key_Shift);
        QVERIFY2(showsOnlyLines(), qPrintable(spec.name()));
        QTest::keyRelease(m_overlay, Qt::Key_Shift);
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, end);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void StyleTest::shapesUseCrosshair()
{
    const auto cursor = [&] { return m_overlay->cursor().shape(); };
    for (const ToolSpec &spec : toolSpecs()) {
        if (!isShape(spec.tool) && spec.tool != Tool::Number)
            continue;
        QVERIFY(openTool(spec));
        for (int variant = 0; variant < spec.variants.size(); ++variant) {
            variantButtons()[variant]->click();
            // 选区内外都能开始画，按住鼠标画的时候也不变。
            for (const QPoint &pos : {QPoint(50, 40), QPoint(200, 150)}) {
                hover(m_overlay, pos);
                QCOMPARE(cursor(), Qt::CrossCursor);
            }
            QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150});
            QCOMPARE(cursor(), Qt::CrossCursor);
            QTest::mouseMove(m_overlay, {400, 250});
            QCOMPARE(cursor(), Qt::CrossCursor);
            QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 250});
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
        }
    }
    // 涂抹和画线要看到笔触的大小，用准星。换回形状后又是十字。
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[0]->click();
    auto *rectangle = propertyBar()->findChild<QToolButton *>("rectangle");
    auto *brush = propertyBar()->findChild<QToolButton *>("brush");
    QTest::mouseClick(brush, Qt::LeftButton);
    hover(m_overlay, {200, 150});
    QCOMPARE(cursor(), Qt::BitmapCursor);
    QTest::mouseClick(rectangle, Qt::LeftButton);
    hover(m_overlay, {200, 150});
    QCOMPARE(cursor(), Qt::CrossCursor);
    QVERIFY(openTool(toolSpec(Tool::Line)));
    hover(m_overlay, {200, 150});
    QCOMPARE(cursor(), Qt::BitmapCursor);
}

void StyleTest::cursorIsKeptWhileMoving()
{
    // 鼠标移动得很快时系统会把指针换成箭头，形状没变也要重新设置，拖动时也一样。
    QTest::mouseMove(m_overlay, {150, 120});
    for (const QPoint &pos : {QPoint(200, 150), QPoint(500, 300)}) {
        const int before = cursorRefreshes;
        QTest::mouseMove(m_overlay, pos);
        QVERIFY(cursorRefreshes > before);
    }
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150});
    const int before = cursorRefreshes;
    QTest::mouseMove(m_overlay, {300, 200});
    QVERIFY(cursorRefreshes > before);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 200});
}

static const bool registered = registerTest<StyleTest>();

#include "StyleTest.moc"
