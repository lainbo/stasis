#include "support/Fixture.h"

#include "capture/HistoryStrip.h"
#include "collage/Canvas.h"
#include "collage/ImageList.h"
#include "platform/Windowing.h"
#include "ui/Appearance.h"
#include "ui/ColorControl.h"
#include "ui/Language.h"
#include "ui/PanelShadow.h"
#include "ui/ShortcutField.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCursor>
#include <QFontDatabase>
#include <QInputMethodEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTabBar>
#include <QVariantAnimation>
#include <QWheelEvent>

QMap<QString, TestFactory> &registeredTests()
{
    static QMap<QString, TestFactory> tests;
    return tests;
}

void Fixture::initTestCase()
{
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dataDir.path());
    // 前一个是 macOS 用的，后一个是 Windows 用的。
    for (const char *name : {"TMPDIR", "TMP"})
        qputenv(name, m_dataDir.path().toLocal8Bit());
    qApp->installEventFilter(&m_monitor);
    // 和真实的程序用同一个字体。在后台运行时 Qt 默认用另一个。
#ifdef Q_OS_WIN
    // 离屏模式在 Windows 上不会自己找系统的字体。只载入测试用到的，结果和电脑上另外装了哪些字体无关。
    for (const char *file :
         {"msyh.ttc", "msyhbd.ttc", "simsun.ttc", "georgia.ttf", "cour.ttf", "times.ttf", "lucon.ttf", "consola.ttf"})
        QVERIFY2(QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR") + "/Fonts/" + file) >= 0, file);
    QApplication::setFont(QFont(kInterfaceFont, 9));
#else
    QApplication::setFont(QFont(".AppleSystemUIFont"));
#endif
    m_toolTip = std::make_unique<ui::ToolTip>();
}

void Fixture::init()
{
    Shortcuts::shared()->restoreDefaults();
    QSettings().clear();
    QDir(m_recordingDir).removeRecursively();
    QDir().mkpath(m_recordingDir);
    QSettings().setValue("recording/directory", m_recordingDir);
    QDir(m_imageDir).removeRecursively();
    QDir().mkpath(m_imageDir);
    QSettings().setValue("output/imageDirectory", m_imageDir);
    shownInFolder.clear();
    FakeVideo::reset();
    QSettings().setValue("language", "zh-Hans");
    ui::applySavedLanguage();
    ui::applySavedColorScheme();
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
    previousAppRestored = false;
    screensCanJoin = true;
    glassSupported = true;
    glassInset = 0;
    takenHotkeys.clear();
    FakeRecording::error.clear();
    roomToRecord = true;
    microphoneAllowed = false;
    microphoneWillBeAllowed = false;
    keyPressesAllowed = false;
    accessSettingsOpened = false;
    systemSettingsOpen = false;
    systemSettingsPlace = {};
    elementAccessNeedsAdding = false;
    setMemoryFull(false);
    loginItemState = platform::LoginItem::Off;
    loginItemDenied = false;
    loginItemError.clear();
    FakeHttpRequest::signature.reset();
    FakePasswords::reset();
    FakeInstaller::obstacle.clear();
    FakeInstaller::error.clear();
    FakeInstaller::folder = m_dataDir.filePath("更新");
    QCoreApplication::setApplicationVersion("0.1.0");
    m_updater = std::make_unique<update::Updater>();
    m_history = {};
    // 上一个用例的截图可能还在往里写。
    QThreadPool::globalInstance()->waitForDone();
    QDir(m_archiveDir).removeRecursively();
    m_archive = std::make_unique<ScreenshotArchive>(m_archiveDir);
    openWithSelection();
}

void Fixture::cleanup()
{
    m_session.reset();
    m_settings.reset();
    if (collage::CollageWindow *window = collage::collageWindow()) {
        // 和用户关闭窗口时一样，先隐藏，结束在输入框里的输入。
        window->hide();
        delete window;
    }
    for (QWidget *window : QApplication::topLevelWidgets())
        delete qobject_cast<trim::TrimWindow *>(window);
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->objectName() == "accessGuide") {
            // 它的阴影窗口跟着删除，列表里后面的不能再用。
            delete window;
            break;
        }
    }
    qDeleteAll(pins());
    HistoryStrip::closeAll();
    const QStringList unshadowed = std::exchange(m_monitor.unshadowed, {});
    QVERIFY2(unshadowed.isEmpty(),
             qPrintable("浮岛样式的面板要有阴影，用 ui/PanelShadow.h 里的 add…Shadow()：" + unshadowed.join(", ")));
    const QStringList unprepared = std::exchange(m_monitor.unprepared, {});
    QVERIFY2(unprepared.isEmpty(),
             qPrintable("显示之前没有用 platform::prepare…Window() 设置层级：" + unprepared.join(", ")));
}

void Fixture::open(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows,
                   const std::function<void(CaptureSession *)> &start)
{
    m_session = std::make_unique<CaptureSession>(frames, windows, m_history, *m_archive);
    start(m_session.get());
    for (QWidget *window : QApplication::topLevelWidgets()) {
        // 前一次截图的窗口可能还在淡出，已经禁用。
        if (auto *overlay = qobject_cast<CaptureOverlay *>(window);
            overlay && overlay->isEnabled() && overlay->geometry() == frames.first().geometry)
            m_overlay = overlay;
    }
    m_view = m_overlay;
    QVERIFY(QTest::qWaitForWindowExposed(m_overlay));
}

void Fixture::openWithSelection(const platform::ScreenFrame &frame)
{
    open({frame});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    finishFades(m_overlay);
}

bool Fixture::openTool(const ToolSpec &spec)
{
    for (QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->defaultAction()->text() == spec.name()) {
            if (!button->isChecked())
                QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
            return button->isChecked();
        }
        if (!button->menu())
            continue;
        for (QAction *item : button->menu()->actions()) {
            if (item->text() != spec.name())
                continue;
            QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(button->width() - 5, button->height() / 2));
            if (!QTest::qWaitFor([&] { return button->menu()->isVisible(); }))
                return false;
            button->menu()->setActiveAction(item);
            QTest::keyClick(button->menu(), Qt::Key_Return);
            // 离屏模式关闭菜单后不会把激活状态还给截图窗口，真实系统会。
            m_view->activateWindow();
            return button->defaultAction()->text() == spec.name() && button->isChecked();
        }
    }
    return false;
}

void Fixture::openShape(Tool tool, int variant, int width)
{
    QVERIFY(openTool(toolSpec(tool)));
    // 粗细只能在空心时调，切换到实心后保留。
    variantButtons()[kOutlined]->click();
    propertyBar()->findChild<QSlider *>()->setValue(width);
    variantButtons()[variant]->click();
}

void Fixture::draw(const ToolSpec &spec, const QPoint &from, const QPoint &to)
{
    drag(m_view, m_view->mapFromGlobal(from), m_view->mapFromGlobal(to));
    if (spec.tool != Tool::Text)
        return;
    typeText("文字标注文字标注文字标注");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
}

QTextEdit *Fixture::textEditor() const
{
    auto *editor = m_view->findChild<QTextEdit *>();
    return editor && editor->isVisible() ? editor : nullptr;
}

void Fixture::typeText(const QString &text)
{
    QInputMethodEvent event;
    event.setCommitString(text);
    QApplication::sendEvent(QApplication::focusWidget(), &event);
}

void Fixture::clickAndType(const QPoint &pos, const QString &text)
{
    QVERIFY(openTool(toolSpec(Tool::Text)));
    clickView(pos);
    QVERIFY(textEditor());
    QVERIFY(textEditor()->hasFocus());
    typeText(text);
}

void Fixture::closeTool()
{
    for (QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->isChecked())
            QTest::mouseClick(button, Qt::LeftButton, {}, {10, 10});
    }
    QVERIFY(!propertyBar()->isVisible());
}

QImage Fixture::drawnOnce(const QRect &rect)
{
    drag(m_overlay, rect.topLeft(), rect.topLeft() + QPoint(rect.width(), rect.height()));
    const QImage image = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    return image;
}

bool Fixture::repaintsEverythingChangedBy(const std::function<void()> &action)
{
    finishFades();
    QHash<QWidget *, QImage> before;
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && qobject_cast<AnnotationView *>(window))
            before.insert(window, window->grab().toImage());
    }
    QCoreApplication::processEvents();
    m_monitor.painted = {};
    m_monitor.updated = false;
    action();
    if (!QTest::qWaitFor([this] { return m_monitor.updated && !m_monitor.painted.isEmpty(); }))
        return false;
    QCoreApplication::processEvents();
    const auto painted = m_monitor.painted;
    return std::ranges::all_of(before.asKeyValueRange(), [&](const auto &window) {
        const QRegion region = painted.value(window.first);
        const QImage after = window.first->grab().toImage();
        return std::ranges::all_of(changedPixels(window.second, after),
                                   [&](const QPoint &pixel) { return region.contains(pixel); });
    });
}

QImage Fixture::shown() const
{
    finishFades(m_view);
    QImage image(kScreenSize * kScale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(kScale);
    m_view->render(&image, m_view->pos());
    return image;
}

QImage Fixture::shownWithCursor(const QPoint &mouse) const
{
    QImage image = shown();
    const QCursor cursor = m_overlay->cursor();
    QPainter(&image).drawPixmap(mouse - cursor.hotSpot(), cursor.pixmap());
    return image;
}

void Fixture::selectionEdges_data()
{
    QTest::addColumn<QPoint>("from");
    QTest::addColumn<QRect>("expected");
    QTest::addColumn<Qt::CursorShape>("cursor");
    const int left = kSelection.x();
    const int top = kSelection.y();
    const int right = left + kSelection.width();
    const int bottom = top + kSelection.height();
    const QPoint center = kSelection.center();
    // 每一项都拖动 (30, 20)。
    QTest::newRow("左上角") << QPoint(left, top) << kSelection.adjusted(30, 20, 0, 0) << Qt::SizeFDiagCursor;
    QTest::newRow("右上角") << QPoint(right, top) << kSelection.adjusted(0, 20, 30, 0) << Qt::SizeBDiagCursor;
    QTest::newRow("左下角") << QPoint(left, bottom) << kSelection.adjusted(30, 0, 0, 20) << Qt::SizeBDiagCursor;
    QTest::newRow("右下角") << QPoint(right, bottom) << kSelection.adjusted(0, 0, 30, 20) << Qt::SizeFDiagCursor;
    QTest::newRow("左边") << QPoint(left, center.y()) << kSelection.adjusted(30, 0, 0, 0) << Qt::SizeHorCursor;
    QTest::newRow("右边") << QPoint(right, center.y()) << kSelection.adjusted(0, 0, 30, 0) << Qt::SizeHorCursor;
    QTest::newRow("上边") << QPoint(center.x(), top) << kSelection.adjusted(0, 20, 0, 0) << Qt::SizeVerCursor;
    QTest::newRow("下边") << QPoint(center.x(), bottom) << kSelection.adjusted(0, 0, 0, 20) << Qt::SizeVerCursor;
    QTest::newRow("内部") << center << kSelection.translated(30, 20) << Qt::SizeAllCursor;
}

void Fixture::everyVariant_data()
{
    QTest::addColumn<int>("tool");
    QTest::addColumn<int>("variant");
    for (int tool = 0; tool < toolSpecs().size(); ++tool) {
        for (int variant = 0; variant < toolSpecs()[tool].variants.size(); ++variant)
            QTest::addRow("%s-%d", qPrintable(toolSpecs()[tool].settingsKey), variant) << tool << variant;
    }
}

bool Fixture::isButtonEnabled(const QString &text) const
{
    const QList<QToolButton *> buttons = toolbar()->findChildren<QToolButton *>();
    return std::ranges::any_of(buttons, [&](const QToolButton *button) {
        return button->defaultAction()->text() == text && button->isEnabled();
    });
}

QList<QAbstractButton *> Fixture::colorButtons(const QWidget *menu)
{
    QList<QAbstractButton *> buttons =
        menu->findChild<ui::ColorControl *>()->findChildren<QAbstractButton *>(Qt::FindDirectChildrenOnly);
    std::ranges::sort(buttons, {}, &QWidget::x);
    return buttons;
}

QWidget *Fixture::openColorPicker(const QWidget *menu)
{
    QTest::mouseClick(colorButtons(menu).last(), Qt::LeftButton);
    return QApplication::activePopupWidget();
}

void Fixture::typeColor(const QString &color) const
{
    auto *input = openColorPicker()->findChild<QLineEdit *>();
    input->setText(color);
    QTest::keyClick(input, Qt::Key_Return);
}

QWidget *Fixture::outlineMenu() const
{
    auto *menu = m_view->findChild<QWidget *>("outlineMenu");
    return menu && menu->isVisible() ? menu : nullptr;
}

void Fixture::pointAt(const QWidget *widget) const
{
    QCursor::setPos(widget->mapToGlobal(widget->rect().center()));
    QCoreApplication::processEvents();
}

void Fixture::typeKeys(const QString &text) const
{
    for (const QChar character : text)
        QTest::keyClick(m_overlay->windowHandle(), character.toLatin1());
}

QListWidget *Fixture::fontList() const
{
    auto *list = m_view->findChild<QListWidget *>();
    return list && list->isVisible() ? list : nullptr;
}

CaptureOverlay *Fixture::secondOverlay() const
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *overlay = qobject_cast<CaptureOverlay *>(window); overlay && overlay != m_overlay)
            return overlay;
    }
    return nullptr;
}

void Fixture::typeNextNumber(const QString &number)
{
    QTest::mouseClick(nextNumberInput(), Qt::LeftButton);
    QTest::keyClicks(nextNumberInput(), number);
    QTest::keyClick(nextNumberInput(), Qt::Key_Return);
    QCOMPARE(nextNumberInput()->text(), number);
}

QString Fixture::recognizedText()
{
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(toolbar(), platform::tr("command.extractText"));
    // 没有识别到时会弹出警告，关掉它才能继续。
    QTimer closeWarning;
    connect(&closeWarning, &QTimer::timeout, this, [] {
        if (QWidget *warning = QApplication::activeModalWidget())
            warning->close();
    });
    closeWarning.start(100);
    return finished.wait(20000) ? QGuiApplication::clipboard()->text() : QString();
}

void Fixture::skipMotion(int time) const
{
    if (auto *settle = m_session->findChild<QTimer *>("settle"); settle && settle->isActive()) {
        settle->start(0);
        QVERIFY(QTest::qWaitFor([&] { return !settle->isActive(); }));
    }
    for (auto *motion : m_session->findChildren<QVariantAnimation *>()) {
        if (motion->state() == QAbstractAnimation::Running)
            motion->setCurrentTime(std::min(time, motion->duration()));
    }
}

void Fixture::finishFades(QObject *root)
{
    const auto advance = [](QObject *object) {
        for (auto *motion : object->findChildren<QVariantAnimation *>()) {
            const QString name = motion->objectName();
            if (motion->state() == QAbstractAnimation::Running
                && (name == "stasisFade" || name == "stasisWindowFade" || name == "stasisMotion"))
                motion->setCurrentTime(motion->duration());
        }
    };
    if (root) {
        if (auto *widget = qobject_cast<QWidget *>(root))
            advance(widget->window());
        else
            advance(root);
        return;
    }
    for (QWidget *window : QApplication::topLevelWidgets())
        advance(window);
}

QVariantAnimation *Fixture::runningAnimation(const QObject *root, const QString &name)
{
    for (auto *animation : root->findChildren<QVariantAnimation *>()) {
        if (animation->objectName() == name && animation->state() == QAbstractAnimation::Running)
            return animation;
    }
    return nullptr;
}

// 预览框的边框画在范围的内侧，这里从边框里面的亮处往外算回去。
QRect Fixture::shownArea() const
{
    // 放大镜里的画面没有压暗，先收起来。
    QWidget *lens = magnifier(m_overlay);
    if (lens)
        lens->hide();
    const QImage screen = shown();
    if (lens)
        lens->show();
    QRect bright;
    for (int y = 0; y < screen.height(); ++y) {
        // 尺寸标签里的字也是白色，但是没有这么长的一条。
        constexpr int shortest = 30;
        int length = 0;
        for (int x = 0; x < screen.width(); ++x) {
            length = screen.pixel(x, y) == qRgb(255, 255, 255) ? length + 1 : 0;
            if (length >= shortest)
                bright |= QRect(x - length + 1, y, length, 1);
        }
    }
    if (bright.isEmpty())
        return {};
    const int border = 2 * kScale;
    bright.adjust(-border, -border, border, border);
    return QRect(bright.topLeft() / kScale, bright.size() / kScale);
}

QToolButton *Fixture::buttonIn(const QWidget *bar, const QString &text)
{
    for (QToolButton *button : bar->findChildren<QToolButton *>()) {
        if (button->defaultAction()->text() == text)
            return button;
    }
    return nullptr;
}

void Fixture::clickButton(const QWidget *bar, const QString &text) const
{
    QToolButton *button = buttonIn(bar, text);
    QVERIFY2(button, qPrintable("找不到按钮：" + text));
    QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
}

QWidget *Fixture::scrollWindow(const QString &name) const
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && window->objectName() == name)
            return window;
    }
    return nullptr;
}

CaptureToolbar *Fixture::scrollToolbar() const
{
    const QWidget *window = scrollWindow("scrollToolbar");
    return window ? window->findChild<CaptureToolbar *>() : nullptr;
}

void Fixture::startLongCapture(const ScrollingPage &page, const QRect &selection)
{
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    clickButton(toolbar(), platform::tr("command.longCapture"));
    // 真实的画面要露出来，滚轮才能滚动下面的网页。
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    QVERIFY(FakeStream::current);
    page.sendFrame();
}

QImage Fixture::stoppedLongCapture() const
{
    clickButton(scrollToolbar(), platform::tr("command.longCapture"));
    // 离屏模式切换窗口要等一会儿，之后快捷键才能用。
    if (!QTest::qWaitForWindowActive(m_overlay))
        return {};
    return exported();
}

QWidget *Fixture::magnifier(const CaptureOverlay *overlay) const
{
    auto *lens = overlay->findChild<QWidget *>("magnifier");
    return lens && lens->isVisible() ? lens : nullptr;
}

QString Fixture::magnifierText(const QString &name) const
{
    const QWidget *lens = magnifier(m_overlay);
    return lens ? lens->findChild<QLabel *>(name)->text() : QString();
}

void Fixture::pressMouse(QWidget *widget, const QPoint &pos, Qt::KeyboardModifiers modifiers) const
{
    QCursor::setPos(widget->mapToGlobal(pos));
    // 离屏模式会为此发送一次移动。
    QCoreApplication::processEvents();
    // 和系统一样从窗口发送，程序才知道鼠标按着。
    QTest::mousePress(widget->window()->windowHandle(), Qt::LeftButton, modifiers,
                      widget->mapTo(widget->window(), pos));
}

void Fixture::releaseMouse(QWidget *widget) const
{
    QWindow *window = widget->window()->windowHandle();
    QTest::mouseRelease(window, Qt::LeftButton, {}, window->mapFromGlobal(QCursor::pos()));
}

void Fixture::tapKey(QWidget *widget, Qt::Key key, int count, Qt::KeyboardModifiers modifiers) const
{
    for (int i = 0; i < count; ++i)
        QTest::keyClick(widget->window()->windowHandle(), key, modifiers);
}

QList<PinnedImage *> Fixture::pins() const
{
    QList<PinnedImage *> found;
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *pin = qobject_cast<PinnedImage *>(window))
            found.append(pin);
    }
    return found;
}

PinnedImage *Fixture::pinSelection(const platform::ScreenFrame &frame, const QRect &selection)
{
    open({frame});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    const QList<PinnedImage *> before = pins();
    clickButton(toolbar(), platform::tr("command.pin"));
    for (PinnedImage *pin : pins()) {
        if (!before.contains(pin))
            return pin;
    }
    return nullptr;
}

void Fixture::dragPin(PinnedImage *pin, const QPoint &from, const QPoint &offset, Qt::KeyboardModifiers modifiers) const
{
    const QPoint start = pin->mapToGlobal(from);
    QTest::mousePress(pin, Qt::LeftButton, modifiers, from);
    for (const QPoint &pos : {start + offset / 2, start + offset})
        QTest::mouseEvent(QTest::MouseMove, pin, Qt::LeftButton, modifiers, pin->mapFromGlobal(pos));
    QTest::mouseRelease(pin, Qt::LeftButton, modifiers, pin->mapFromGlobal(start + offset));
}

void Fixture::choosePinMenu(PinnedImage *pin, const QString &text) const
{
    const QPoint center = pin->rect().center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, center, pin->mapToGlobal(center));
    QApplication::sendEvent(pin, &event);
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    QVERIFY(menu);
    for (QAction *action : menu->actions()) {
        if (action->text() != text)
            continue;
        menu->setActiveAction(action);
        QTest::keyClick(menu, Qt::Key_Return);
        return;
    }
    menu->close();
    QFAIL(qPrintable("右键菜单里没有：" + text));
}

QImage Fixture::copiedPin(PinnedImage *pin) const
{
    QGuiApplication::clipboard()->clear();
    choosePinMenu(pin, platform::tr("pin.copy"));
    return QGuiApplication::clipboard()->image();
}

void Fixture::annotatePin(PinnedImage *pin)
{
    choosePinMenu(pin, platform::tr("pin.annotate"));
    m_view = pin;
    QVERIFY(toolbar()->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(pin));
}

QImage Fixture::shownPin(PinnedImage *pin) const
{
    QImage image(pin->size() * kScale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(kScale);
    pin->render(&image);
    return image;
}

CaptureToolbar *Fixture::recordingBar() const
{
    const QWidget *window = scrollWindow("recordingBar");
    if (!window)
        return nullptr;
    const auto bars = window->findChildren<CaptureToolbar *>();
    const auto visible = std::ranges::find_if(bars, &QWidget::isVisible);
    return visible != bars.end() ? *visible : nullptr;
}

QWidget *Fixture::recordingFrame() const
{
    return scrollWindow("recordingFrame");
}

QWidget *Fixture::recordingEdge(const QPoint &pos) const
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && window->objectName() == "recordingEdge" && window->geometry().contains(pos))
            return window;
    }
    return nullptr;
}

QWidget *Fixture::shadowWindow(const QWidget *panel)
{
    const QRect around = QRect(panel->mapToGlobal(QPoint()), panel->size()) + ui::panelShadowReach();
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && window->objectName() == "panelShadow" && window->geometry().contains(around))
            return window;
    }
    return nullptr;
}

int Fixture::windowShadowAt(const QWidget *panel, const QPoint &pos)
{
    QWidget *shadow = shadowWindow(panel);
    if (!shadow)
        return -1;
    QImage image(shadow->size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    shadow->render(&image, QPoint(), QRegion(), QWidget::DrawChildren);
    const QPoint inWindow = panel->mapToGlobal(pos) - shadow->pos();
    return image.rect().contains(inWindow) ? qAlpha(image.pixel(inWindow)) : 0;
}

QMenu *Fixture::openList(QComboBox *box)
{
    QTest::mouseClick(box, Qt::LeftButton);
    auto *menu = box->findChild<QMenu *>();
    return menu && QTest::qWaitFor([menu] { return menu->isVisible(); }) ? menu : nullptr;
}

void Fixture::openRecorder(const QStringList &options, const QRect &selection)
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    clickButton(toolbar(), platform::tr("command.record"));
    QVERIFY(recordingBar());
    for (const QString &option : options)
        clickButton(recordingBar(), option);
}

void Fixture::answerDialogs(QList<std::function<void(QDialog *)>> answers)
{
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [timer, answers]() mutable {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        // 已经回答过，还没有关上。
        if (!dialog || dialog->property("answered").toBool())
            return;
        dialog->setProperty("answered", true);
        const auto answer = answers.takeFirst();
        if (answers.isEmpty())
            timer->deleteLater();
        answer(dialog);
    });
    timer->start(20);
}

QString Fixture::clickAndAnswer(const QString &text, const QString &choice)
{
    QString title;
    // 对话框关闭之前不会返回，所以先安排好怎样结束它。
    QTimer::singleShot(100, this, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        title = box->text();
        for (QAbstractButton *button : box->buttons()) {
            if (button->text() == choice)
                button->click();
        }
    });
    clickButton(recordingBar(), text);
    [[maybe_unused]] const bool closed =
        QTest::qWaitFor([&] { return !title.isEmpty() && !QApplication::activeModalWidget(); });
    return title;
}

void Fixture::startSmartMosaic()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QVERIFY(button && button->isVisible() && button->isEnabled());
    QTest::mouseClick(button, Qt::LeftButton);
    // 识别完之前不能再点。
    QVERIFY(!button->isEnabled());
}

void Fixture::runSmartMosaic()
{
    startSmartMosaic();
    QTRY_VERIFY_WITH_TIMEOUT(propertyBar()->findChild<QToolButton *>("smartMosaic")->isEnabled(), 20000);
}

QString Fixture::smartMosaicStatus() const
{
    const auto *label = propertyBar()->findChild<QLabel *>("smartMosaicStatus");
    if (!label->isVisible())
        return {};
    const bool complete = label->width() >= label->sizeHint().width()
        && propertyBar()->rect().contains(QRect(label->mapTo(propertyBar(), QPoint()), label->size()))
        && m_view->rect().contains(propertyBar()->geometry());
    return complete ? label->text() : "显示不全：" + label->text();
}

QList<QPoint> Fixture::qrMarkers() const
{
    QList<QPoint> markers;
    for (const QWidget *marker : m_overlay->findChildren<QWidget *>("qrMarker")) {
        if (marker->isVisible())
            markers.append(marker->geometry().center() + QPoint(1, 1));
    }
    std::ranges::sort(markers, {}, &QPoint::y);
    return markers;
}

QWidget *Fixture::qrCard() const
{
    auto *card = m_overlay->findChild<QWidget *>("qrCard");
    return card && card->isVisible() ? card : nullptr;
}

bool Fixture::openQrCard(const QPoint &code)
{
    if (!QTest::qWaitFor([&] { return qrMarkers().contains(code); }))
        return false;
    hover(m_overlay, code);
    return qrCard();
}

void Fixture::saveWith(const std::function<void(QFileDialog *)> &finish)
{
    // 保存对话框会一直等到用户操作，所以先安排好怎样结束它。
    QTimer::singleShot(0, this, [&] { finish(qobject_cast<QFileDialog *>(QApplication::activeModalWidget())); });
    QTest::keySequence(scrollToolbar() ? static_cast<QWidget *>(scrollToolbar()) : m_overlay, QKeySequence::Save);
    QThreadPool::globalInstance()->waitForDone();
}

QString Fixture::openedTool() const
{
    if (!propertyBar()->isVisible())
        return {};
    for (const QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->isChecked())
            return button->defaultAction()->text();
    }
    return {};
}

QWidget *Fixture::historyStrip()
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && window->isEnabled() && window->objectName() == "historyStrip")
            return window;
    }
    return nullptr;
}

void Fixture::openSettings()
{
    m_session.reset();
    m_globalShortcuts.registerAll();
    m_settings = std::make_unique<settings::SettingsWindow>(&m_globalShortcuts, m_history, *m_archive, m_updater.get());
    m_settings->setAttribute(Qt::WA_DeleteOnClose, false);
    platform::showInFront(m_settings.get());
    QVERIFY(QTest::qWaitForWindowActive(m_settings.get()));
}

QWidget *Fixture::shortcutRow(const QString &name) const
{
    for (const QLabel *label : m_settings->findChildren<QLabel *>()) {
        if (label->text() == name && label->parentWidget()->findChild<ui::ShortcutField *>())
            return label->parentWidget();
    }
    return nullptr;
}

QString Fixture::shownShortcut(const QString &name) const
{
    return shortcutRow(name)->findChild<ui::ShortcutField *>()->text();
}

QString Fixture::shortcutProblem(const QString &name) const
{
    const auto *problem = shortcutRow(name)->findChild<QLabel *>("problem");
    return problem->isVisible() ? problem->text() : QString();
}

void Fixture::openTab(const QString &name) const
{
    auto *tabs = m_settings->findChild<QTabBar *>();
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->tabText(i) == name)
            QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(i).center());
    }
    finishFades(m_settings.get());
    QCOMPARE(tabs->tabText(tabs->currentIndex()), name);
}

void Fixture::startChanging(const QString &name) const
{
    if (!showsShortcut(name))
        openTab(std::ranges::any_of(toolSpecs(), [&](const ToolSpec &spec) { return spec.name() == name; })
                    ? platform::tr("settings.shortcuts.annotation")
                    : platform::tr("settings.shortcuts.capture"));
    auto *field = shortcutRow(name)->findChild<ui::ShortcutField *>();
    QTest::mouseClick(field, Qt::LeftButton);
    QCOMPARE(field->text(), platform::tr("settings.shortcuts.press"));
}

void Fixture::changeShortcut(const QString &name, Qt::Key key, Qt::KeyboardModifiers modifiers) const
{
    startChanging(name);
    QTest::keyClick(m_settings->windowHandle(), key, modifiers);
}

void Fixture::openSettingsPage(const QString &name)
{
    openSettings();
    auto *menu = m_settings->findChild<QListWidget *>();
    const auto items = menu->findItems(name, Qt::MatchExactly);
    QCOMPARE(items.size(), 1);
    QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, menu->visualItemRect(items.first()).center());
    finishFades(m_settings.get());
    QCOMPARE(menu->currentItem(), items.first());
}

void Fixture::clickPushButton(const QWidget *parent, const QString &text) const
{
    for (auto *button : parent->findChildren<QPushButton *>()) {
        if (button->text() == text && button->isVisible()) {
            QTest::mouseClick(button, Qt::LeftButton);
            return;
        }
    }
    QFAIL(qPrintable("没有显示按钮：" + text));
}

void Fixture::chooseOption(const QString &page, const QString &name)
{
    openSettingsPage(page);
    const auto buttons = m_settings->findChildren<QRadioButton *>();
    const auto button = std::ranges::find(buttons, name, &QRadioButton::text);
    if (button != buttons.end())
        QTest::mouseClick(*button, Qt::LeftButton, {}, QPoint(10, (*button)->height() / 2));
    // 语言和主题都有“跟随系统”，已经选了主题时不再动语言。
    for (auto *box : button == buttons.end() ? m_settings->findChildren<QComboBox *>() : QList<QComboBox *>()) {
        const int wanted = box->findText(name);
        if (!box->isVisible() || wanted < 0)
            continue;
        QMenu *menu = openList(box);
        QVERIFY(menu);
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(menu->actions().at(wanted)).center());
    }
    QVERIFY(chosenOptions().contains(name));
}

QStringList Fixture::chosenOptions() const
{
    QStringList chosen;
    for (const auto *button : m_settings->findChildren<QRadioButton *>()) {
        if (button->isVisible() && button->isChecked())
            chosen.append(button->text());
    }
    for (const auto *box : m_settings->findChildren<QComboBox *>()) {
        if (box->isVisible())
            chosen.append(box->currentText());
    }
    return chosen;
}

QCheckBox *Fixture::settingsOption(const QString &name) const
{
    for (QCheckBox *option : m_settings->findChildren<QCheckBox *>()) {
        if (option->text() == name && option->isVisible())
            return option;
    }
    return nullptr;
}

void Fixture::openCollage(const QList<QImage> &images)
{
    m_session.reset();
    collage::showCollage(images);
    QVERIFY(QTest::qWaitForWindowActive(collage::collageWindow()));
}

void Fixture::pressInCollage(const QKeySequence &keys) const
{
    // 前面可能在别的窗口里操作过。
    collage::collageWindow()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(collage::collageWindow()));
    QTest::keySequence(collage::collageWindow()->windowHandle(), keys);
}

QWidget *Fixture::collageList() const
{
    return collage::collageWindow()->findChild<collage::ImageList *>()->viewport();
}

QWidget *Fixture::collageCanvas() const
{
    return collage::collageWindow()->findChild<collage::Canvas *>()->viewport();
}

QRect Fixture::shownInCollage(const QColor &color) const
{
    const QImage shown = collageCanvas()->grab().toImage();
    QRect area;
    for (int y = 0; y < shown.height(); ++y) {
        for (int x = 0; x < shown.width(); ++x) {
            if (shown.pixel(x, y) == color.rgb())
                area |= QRect(x, y, 1, 1);
        }
    }
    return area;
}

QImage Fixture::copiedCollage() const
{
    QGuiApplication::clipboard()->clear();
    pressInCollage(QKeySequence::Copy);
    return QGuiApplication::clipboard()->image();
}

void Fixture::typeInCollage(const QString &name, const QString &number) const
{
    ui::NumberField *field = collageField(name);
    QVERIFY2(field->isEnabled(), qPrintable("不能输入：" + name));
    QTest::mouseClick(field, Qt::LeftButton);
    QTest::keyClicks(field, number);
}

QAbstractButton *Fixture::collageButton(const QString &text) const
{
    for (auto *button : collage::collageWindow()->findChildren<QAbstractButton *>()) {
        if (button->text() == text && button->isVisible())
            return button;
    }
    return nullptr;
}

void Fixture::clickInCollage(const QString &text) const
{
    QAbstractButton *button = collageButton(text);
    QVERIFY2(button, qPrintable("拼图窗口里没有：" + text));
    QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
}
