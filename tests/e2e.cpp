// 用自己生成的截图画面打开真实的截图界面，发送鼠标和键盘事件，检查导出的图片和界面状态。
// 在 Qt 的离屏模式下运行，不显示窗口，也不接触系统剪贴板和用户设置。
// 不覆盖 src/app 和 src/platform：截屏、权限、全局快捷键、真实的窗口层级要运行 Stasis.app 检查。

#include "annotation/Style.h"
#include "capture/CaptureOverlay.h"
#include "capture/CaptureSession.h"
#include "capture/CaptureToolbar.h"
#include "capture/PropertyBar.h"
#include "capture/Tools.h"
#include "platform/Windowing.h"
#include "ui/ColorControl.h"
#include "ui/Colors.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColorSpace>
#include <QColorTransform>
#include <QCursor>
#include <QFileDialog>
#include <QHash>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QSlider>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <utility>

using namespace stasis;

namespace {

constexpr int kScale = 2;
constexpr QSize kScreenSize(800, 600);
constexpr QRect kSelection(100, 80, 500, 300);

// 准备好、还没显示的窗口。
QSet<const QWidget *> preparedWindows;
bool previousAppRestored = false;
int cursorRefreshes = 0;

} // namespace

// 测试用的平台实现，只记录调用。
namespace stasis::platform {

void prepareOverlayWindow(QWidget *window)
{
    preparedWindows.insert(window);
}

void preparePopupWindow(QWidget *popup)
{
    preparedWindows.insert(popup);
}

void activateApp()
{
}

void restorePreviousApp()
{
    previousAppRestored = true;
}

void refreshCursor()
{
    ++cursorRefreshes;
}

} // namespace stasis::platform

namespace {

// 记录两件事：没有先设置层级就显示的窗口，以及截图窗口重绘过的范围。
class WindowMonitor : public QObject {
public:
    QStringList unprepared;
    QRegion painted;

    bool eventFilter(QObject *object, QEvent *event) override
    {
        auto *widget = qobject_cast<QWidget *>(object);
        if (!widget)
            return false;
        const bool overlay = qobject_cast<CaptureOverlay *>(widget);
        if (event->type() == QEvent::Paint && overlay)
            painted |= static_cast<QPaintEvent *>(event)->region();
        if (event->type() == QEvent::Show && (overlay || widget->windowType() == Qt::Popup)
            && !preparedWindows.remove(widget))
            unprepared.append(widget->metaObject()->className());
        return false;
    }
};

// 和 Retina 屏幕的截图一样：物理像素、2 倍缩放、Display P3。
platform::ScreenFrame makeFrame(const QPoint &origin, const std::function<QRgb(int x, int y)> &pixel)
{
    QImage image(kScreenSize * kScale, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixel(x, y, pixel(x, y));
    }
    image.setDevicePixelRatio(kScale);
    image.setColorSpace(QColorSpace::DisplayP3);
    return {QRect(origin, kScreenSize), image};
}

// 白色画面。正片叠底的标注画在白色上，显示的就是它设定的颜色。
platform::ScreenFrame plainFrame(const QPoint &origin = {})
{
    return makeFrame(origin, [](int, int) { return qRgb(255, 255, 255); });
}

// 每个像素的颜色都不同，位置差一个像素也能查出来。
platform::ScreenFrame gradientFrame()
{
    return makeFrame({}, [](int x, int y) { return qRgb(x % 256, y % 256, (x / 256) * 16 + y / 256); });
}

void drag(QWidget *widget, const QPoint &from, const QPoint &to, Qt::KeyboardModifiers modifiers = {})
{
    QTest::mousePress(widget, Qt::LeftButton, modifiers, from);
    // QTest::mouseMove() 不能带修饰键。
    for (const QPoint &pos : {(from + to) / 2, to})
        QTest::mouseEvent(QTest::MouseMove, widget, Qt::NoButton, modifiers, pos);
    QTest::mouseRelease(widget, Qt::LeftButton, modifiers, to);
}

// 和用户双击时一样发送完整的事件，QTest::mouseDClick() 只发送其中一个。
void doubleClick(QWidget *widget, const QPoint &pos)
{
    QTest::mouseClick(widget, Qt::LeftButton, {}, pos);
    QTest::mouseDClick(widget, Qt::LeftButton, {}, pos);
    QTest::mouseRelease(widget, Qt::LeftButton, {}, pos);
}

// 两张同样大小的图片里不同的像素。
QList<QPoint> changedPixels(const QImage &before, const QImage &after)
{
    QList<QPoint> pixels;
    for (int y = 0; y < after.height(); ++y) {
        for (int x = 0; x < after.width(); ++x) {
            if (before.pixel(x, y) != after.pixel(x, y))
                pixels.append({x, y});
        }
    }
    return pixels;
}

// pixels 里最多的颜色，换算回 sRGB。边缘有抗锯齿，单个像素的颜色不准。
QColor mainColor(const QImage &image, const QList<QPoint> &pixels)
{
    QHash<QRgb, int> counts;
    for (const QPoint &pixel : pixels)
        ++counts[image.pixel(pixel)];
    const auto most = std::ranges::max_element(counts);
    const auto toSRgb = image.colorSpace().transformationToColorSpace(QColorSpace::SRgb);
    return toSRgb.map(QColor::fromRgb(most.key()));
}

bool sameColor(const QColor &a, const QColor &b)
{
    return std::abs(a.red() - b.red()) <= 2 && std::abs(a.green() - b.green()) <= 2
        && std::abs(a.blue() - b.blue()) <= 2;
}

} // namespace

class CaptureTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void exportKeepsScreenPixels();
    void selectionCanBeAdjusted_data();
    void selectionCanBeAdjusted();
    void selectionStaysOnScreen();
    void windowCannotBeResized();
    void toolbarStaysVisible_data();
    void toolbarStaysVisible();
    void otherMouseButtons();
    void doubleClickCopies();
    void everyVariantCanBeDrawnAndEdited_data();
    void everyVariantCanBeDrawnAndEdited();
    void selectedAnnotationCanBeChanged_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void selectedAnnotationCanBeChanged();
    void annotationOutsideSelectionCanBeMoved();
    void endpointsCanMeet();
    void highlighterKeepsTextReadable();
    void shiftLocksDirection_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void shiftLocksDirection();
    void shiftCanChangeWhileDragging_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void shiftCanChangeWhileDragging();
    void clickDrawsNothing();
    void savedStylesStayReadable();
    void panelsKeepShortcutsWorking();
    void panelsFitAfterSwitchingTools();
    void panelGapsIgnoreClicks();
    void defaultColorCanBeChosenAgain();
    void typedColorIsExported();
    void colorCanBePickedFromGradient();
    void wheelChangesWidth_data();
    void wheelChangesWidth();
    void drawingCursorShowsWidthAndColor();
    void cursorIsKeptWhileMoving();
    void onlyOneScreenHasSelection();
    void copyAndSave();
    void saveCanBeCanceledOrFail();

private:
    void open(const QList<platform::ScreenFrame> &frames);
    // 打开一块纯色屏幕，框选 kSelection。
    void openWithSelection();
    CaptureToolbar *toolbar() const { return m_overlay->findChild<CaptureToolbar *>(); }
    PropertyBar *propertyBar() const { return m_overlay->findChild<PropertyBar *>(); }
    QList<QToolButton *> variantButtons() const { return propertyBar()->findChildren<QToolButton *>(); }
    // 二级菜单里的颜色按钮，从左到右。最后一个打开选色面板。
    QList<QAbstractButton *> colorButtons() const;
    QWidget *openColorPicker() const;
    // 打开保存对话框，按 finish 的方式结束它。
    void saveWith(const std::function<void(QFileDialog *)> &finish);
    // 像用户那样从工具栏打开工具。工具栏里没有这个工具时返回 false。
    bool openTool(const ToolSpec &spec);
    QImage exported() const { return m_overlay->selectedImage(); }
    // 用户在 Retina 屏幕上看到的截图窗口，坐标是物理像素。不包括鼠标指针。
    QImage shown() const;
    // 同上，加上停在 mouse 的指针。只有画标注时的准星是图片，其他指针由系统画，这里看不到。
    QImage shownWithCursor(const QPoint &mouse) const;

    QTemporaryDir m_settingsDir;
    WindowMonitor m_monitor;
    std::unique_ptr<CaptureSession> m_session;
    // 第一块屏幕的截图窗口。
    CaptureOverlay *m_overlay = nullptr;
};

void CaptureTest::initTestCase()
{
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    qApp->installEventFilter(&m_monitor);
}

void CaptureTest::init()
{
    QSettings().clear();
    previousAppRestored = false;
    openWithSelection();
}

void CaptureTest::cleanup()
{
    m_session.reset();
    const QStringList unprepared = std::exchange(m_monitor.unprepared, {});
    QVERIFY2(unprepared.isEmpty(),
             qPrintable("显示之前没有用 platform::prepare…Window() 设置层级：" + unprepared.join(", ")));
}

void CaptureTest::open(const QList<platform::ScreenFrame> &frames)
{
    m_session = std::make_unique<CaptureSession>(frames);
    m_session->start();
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *overlay = qobject_cast<CaptureOverlay *>(window);
            overlay && overlay->geometry() == frames.first().geometry)
            m_overlay = overlay;
    }
    QVERIFY(QTest::qWaitForWindowExposed(m_overlay));
}

void CaptureTest::openWithSelection()
{
    open({plainFrame()});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
}

bool CaptureTest::openTool(const ToolSpec &spec)
{
    for (QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->defaultAction()->text() == spec.name) {
            if (!button->isChecked())
                QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
            return button->isChecked();
        }
        if (!button->menu())
            continue;
        for (QAction *item : button->menu()->actions()) {
            if (item->text() != spec.name)
                continue;
            QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(button->width() - 5, button->height() / 2));
            if (!QTest::qWaitFor([&] { return button->menu()->isVisible(); }))
                return false;
            button->menu()->setActiveAction(item);
            QTest::keyClick(button->menu(), Qt::Key_Return);
            // 离屏模式关闭菜单后不会把激活状态还给截图窗口，真实系统会。
            m_overlay->activateWindow();
            return button->defaultAction()->text() == spec.name && button->isChecked();
        }
    }
    return false;
}

QImage CaptureTest::shown() const
{
    QImage image(kScreenSize * kScale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(kScale);
    m_overlay->render(&image);
    return image;
}

QImage CaptureTest::shownWithCursor(const QPoint &mouse) const
{
    QImage image = shown();
    const QCursor cursor = m_overlay->cursor();
    QPainter(&image).drawPixmap(mouse - cursor.hotSpot(), cursor.pixmap());
    return image;
}

void CaptureTest::exportKeepsScreenPixels()
{
    const auto frame = gradientFrame();
    open({frame});
    drag(m_overlay, {101, 83}, {334, 260});

    const QImage image = exported();
    QCOMPARE(image.size(), QSize(233, 177) * kScale);
    QCOMPARE(image.devicePixelRatio(), kScale);
    QCOMPARE(image.colorSpace(), QColorSpace(QColorSpace::DisplayP3));
    // 2 倍屏是 144 DPI。
    QCOMPARE(qRound(image.dotsPerMeterX() * 0.0254), 144);
    const QImage source = frame.image.copy(QRect(QPoint(101, 83) * kScale, image.size()));
    QVERIFY(changedPixels(source, image).isEmpty());
}

void CaptureTest::selectionCanBeAdjusted_data()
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

void CaptureTest::selectionCanBeAdjusted()
{
    QFETCH(QPoint, from);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    const auto frame = gradientFrame();
    open({frame});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));

    QTest::mouseMove(m_overlay, from);
    QCOMPARE(m_overlay->cursor().shape(), cursor);
    drag(m_overlay, from, from + QPoint(30, 20));
    const QImage source = frame.image.copy(QRect(expected.topLeft() * kScale, expected.size() * kScale));
    QCOMPARE(exported().size(), source.size());
    QVERIFY(changedPixels(source, exported()).isEmpty());
}

void CaptureTest::selectionStaysOnScreen()
{
    // 整个选区移到屏幕外时停在边上，大小不变。
    drag(m_overlay, kSelection.center(), kSelection.center() + QPoint(2000, 2000));
    QCOMPARE(exported().size(), kSelection.size() * kScale);
    // 右边拖到和左边重合时选区不消失。
    const QPoint corner(kScreenSize.width() - kSelection.width(), kScreenSize.height() - kSelection.height());
    const int middle = corner.y() + kSelection.height() / 2;
    drag(m_overlay, {corner.x(), middle}, {kScreenSize.width(), middle});
    QVERIFY(m_overlay->hasSelection());
}

void CaptureTest::windowCannotBeResized()
{
    // 系统按这两个尺寸判断窗口能不能缩放。能缩放时，从屏幕边缘按下鼠标是在缩放截图窗口，不会框选。
    const QWindow *window = m_overlay->windowHandle();
    QCOMPARE(window->minimumSize(), kScreenSize);
    QCOMPARE(window->maximumSize(), kScreenSize);
}

void CaptureTest::toolbarStaysVisible_data()
{
    QTest::addColumn<QRect>("selection");
    QTest::addColumn<bool>("inside");
    QTest::newRow("下方放得下") << QRect(100, 80, 500, 300) << false;
    QTest::newRow("只有上方放得下") << QRect(100, 200, 500, 395) << false;
    QTest::newRow("上下都放不下") << QRect(1, 0, 799, 600) << true;
}

void CaptureTest::toolbarStaysVisible()
{
    QFETCH(QRect, selection);
    QFETCH(bool, inside);
    open({plainFrame()});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    QVERIFY(openTool(toolSpecs().first()));
    for (const QWidget *panel : QList<QWidget *>{toolbar(), propertyBar()}) {
        QVERIFY(panel->isVisible());
        QVERIFY(m_overlay->rect().contains(panel->geometry()));
        QCOMPARE(panel->geometry().intersects(selection), inside);
    }
    // 选区贴着屏幕上边时，尺寸标签显示在选区里面。
    const QImage screen = m_overlay->grab().toImage();
    const QRect labelInside(selection.topLeft() + QPoint(8, 8), QSize(20, 8));
    const QImage plain(labelInside.size(), screen.format());
    QImage expected = plain;
    expected.fill(screen.pixelColor(selection.x() + 200, selection.y() + 100));
    QCOMPARE(!changedPixels(expected, screen.copy(labelInside)).isEmpty(), inside);
}

void CaptureTest::otherMouseButtons()
{
    QVERIFY(openTool(toolSpecs().first()));
    const QPoint point = kSelection.center();
    QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, point);
    QVERIFY(m_overlay->hasSelection());

    // 右键没有任何操作：选区、标注和打开的工具都保持原样，也不退出截图。
    drag(m_overlay, point, point + QPoint(100, 50));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const QImage before = shown();
    for (const QPoint &pos : {point, QPoint(20, 20)}) {
        QTest::mouseClick(m_overlay, Qt::RightButton, {}, pos);
        QCOMPARE(shown(), before);
    }
    QCOMPARE(finished.count(), 0);

    // 还没有选区时也一样。
    open({plainFrame()});
    QSignalSpy finishedWithoutSelection(m_session.get(), &CaptureSession::finished);
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, point);
    QCOMPARE(finishedWithoutSelection.count(), 0);
}

void CaptureTest::doubleClickCopies()
{
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const QPoint point = kSelection.center();
    // 选了工具时双击是在画标注。
    QVERIFY(openTool(toolSpecs().first()));
    doubleClick(m_overlay, point);
    QCOMPARE(finished.count(), 0);
    QTest::mouseClick(toolbar()->findChild<QToolButton *>(), Qt::LeftButton, {}, {10, 10});
    QVERIFY(!propertyBar()->isVisible());

    const QImage image = exported();
    doubleClick(m_overlay, point);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
}

void CaptureTest::everyVariantCanBeDrawnAndEdited_data()
{
    QTest::addColumn<int>("tool");
    QTest::addColumn<int>("variant");
    for (int tool = 0; tool < toolSpecs().size(); ++tool) {
        for (int variant = 0; variant < toolSpecs()[tool].variants.size(); ++variant)
            QTest::addRow("%s-%d", qPrintable(toolSpecs()[tool].settingsKey), variant) << tool << variant;
    }
}

// 每种工具的每种样式都要满足的要求。新工具加进 toolSpecs() 后自动检查。
void CaptureTest::everyVariantCanBeDrawnAndEdited()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    const QImage blank = exported();
    QVERIFY2(openTool(spec), "工具栏里打不开这个工具");
    QCOMPARE(variantButtons().size(), spec.variants.size());
    // 只有一种样式时没有可选的，不显示按钮。
    QCOMPARE(variantButtons()[variant]->isVisible(), spec.variants.size() > 1);
    variantButtons()[variant]->click();
    propertyBar()->findChild<QSlider *>()->setValue(annotation::kMaxWidth);

    // 画的过程中，变化的像素都要在重绘范围里，否则屏幕上会留下残影。
    // 用最粗的线条，接近水平，漏算粗细或起伏时超出得最明显。
    const QImage screenBefore = m_overlay->grab().toImage();
    QCoreApplication::processEvents();
    m_monitor.painted = {};
    drag(m_overlay, {200, 200}, {420, 210});
    QTRY_VERIFY(!m_monitor.painted.isEmpty());
    QCoreApplication::processEvents();
    const QRegion painted = m_monitor.painted;
    const QImage screenAfter = m_overlay->grab().toImage();
    for (const QPoint &pixel : changedPixels(screenBefore, screenAfter))
        QVERIFY2(painted.contains(pixel), "bounds() 没有包住画出来的全部内容");

    // 颜色换算到显示器的色彩空间后，看起来和设定值一样。
    const QImage drawn = exported();
    const QList<QPoint> pixels = changedPixels(blank, drawn);
    QVERIFY(!pixels.isEmpty());
    const QColor color = mainColor(drawn, pixels);
    QVERIFY2(sameColor(color, spec.defaultStyle.color), qPrintable("导出的颜色是 " + color.name()));

    // 换成别的工具会取消选中，导出的图片不变：选中时显示的骨架不会被导出。
    const ToolSpec &other = toolSpecs()[(tool + 1) % toolSpecs().size()];
    QVERIFY(openTool(other));
    QCOMPARE(exported(), drawn);

    // 点画出来的地方能选中，工具和样式换成它的。
    const QPoint middle = QPoint(310, 205);
    const auto toMiddle = [&](const QPoint &pixel) {
        return (kSelection.topLeft() + pixel / kScale - middle).manhattanLength();
    };
    const QPoint grab = kSelection.topLeft() + *std::ranges::min_element(pixels, {}, toMiddle) / kScale;
    const QPoint offset(24, 16);
    drag(m_overlay, grab, grab + offset);
    QVERIFY(openTool(spec));
    QVERIFY(variantButtons()[variant]->isChecked());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), annotation::kMaxWidth);

    // 拖动后整体平移，形状不变。
    const QRect visible(QPoint(), drawn.size() - QSize(offset.x(), offset.y()) * kScale);
    QCOMPARE(exported().copy(visible.translated(offset * kScale)), drawn.copy(visible));

    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
}

void CaptureTest::selectedAnnotationCanBeChanged()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    QVERIFY(openTool(spec));
    auto *slider = propertyBar()->findChild<QSlider *>();
    variantButtons()[variant]->click();
    slider->setValue(9);
    drag(m_overlay, {200, 150}, {420, 260});
    const QImage expected = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 先画成别的样子，再改成 expected：拖两个端点，改粗细和样式。
    variantButtons()[(variant + 1) % spec.variants.size()]->click();
    slider->setValue(3);
    drag(m_overlay, {150, 180}, {300, 200});
    QVERIFY(exported() != expected);
    QTest::mouseMove(m_overlay, {300, 200});
    QCOMPARE(m_overlay->cursor().shape(), Qt::PointingHandCursor);
    drag(m_overlay, {300, 200}, {420, 260});
    drag(m_overlay, {150, 180}, {200, 150});
    variantButtons()[variant]->click();
    slider->setValue(9);
    QCOMPARE(exported(), expected);
}

void CaptureTest::annotationOutsideSelectionCanBeMoved()
{
    QVERIFY(openTool(toolSpecs().first()));
    const QImage blank = exported();
    // 从选区里画到选区外。选区外只显示骨架，拖骨架也能移动整个标注。
    const QPoint outside(kSelection.x() + kSelection.width() + 60, 200);
    drag(m_overlay, {300, 200}, outside + QPoint(60, 0));
    QVERIFY(exported() != blank);
    drag(m_overlay, outside, outside + QPoint(0, 300));
    QCOMPARE(exported(), blank);
}

void CaptureTest::endpointsCanMeet()
{
    QVERIFY(openTool(toolSpecs().first()));
    const QImage blank = exported();
    drag(m_overlay, {200, 200}, {400, 200});
    drag(m_overlay, {400, 200}, {200, 200});
    // 两个端点重合后仍然是选中的标注，可以再拉开。
    drag(m_overlay, {200, 200}, {300, 250});
    QVERIFY(exported() != blank);
}

void CaptureTest::highlighterKeepsTextReadable()
{
    // 黑、灰、白三种竖条轮流出现，黑色和灰色相当于文字。
    const auto frame = makeFrame({}, [](int x, int) {
        const int gray = std::array{0, 128, 255}[x / 20 % 3];
        return qRgb(gray, gray, gray);
    });
    open({frame});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage blank = exported();
    const ToolSpec &spec = toolSpec(Tool::Highlighter);
    QVERIFY(openTool(spec));
    // 浏览器页内搜索标出结果用的黄色。
    QCOMPARE(spec.defaultStyle.color, QColor(255, 255, 0));
    const int width = propertyBar()->findChild<QSlider *>()->value();

    // 截图里每个像素的颜色和荧光笔的颜色相乘：黑色不变，白色变成荧光笔的颜色。
    const QColor color = ui::fromSRgb(QColorSpace::DisplayP3).map(spec.defaultStyle.color);
    const auto wrongPixel = [&](const QImage &before, const QImage &after, const QRect &area) -> QString {
        for (int y = area.top() * kScale; y < (area.bottom() + 1) * kScale; ++y) {
            for (int x = area.left() * kScale; x < (area.right() + 1) * kScale; ++x) {
                const int gray = before.pixelColor(x, y).red();
                const QColor expected(color.red() * gray / 255, color.green() * gray / 255, color.blue() * gray / 255);
                const QColor actual = after.pixelColor(x, y);
                if (!sameColor(actual, expected))
                    return expected.name() + " 画成了 " + actual.name();
            }
        }
        return {};
    };

    // 还没画的时候，鼠标指针中间的圆点也透出下面的文字。系统移动指针比程序更新图片快，
    // 所以图片里不能有画面的内容，否则移动时圆点里显示的是旧位置的画面。
    QTest::mouseMove(m_overlay, {305, 150});
    const QImage cursorImage = m_overlay->cursor().pixmap().toImage();
    QTest::mouseMove(m_overlay, {310, 150});
    QCOMPARE(m_overlay->cursor().pixmap().toImage(), cursorImage);
    // 圆点的左半边盖在黑色竖条上，右半边盖在灰色竖条上。
    const QImage screen = shownWithCursor({310, 150});
    const QColor onBlack = screen.pixelColor(QPoint(306, 150) * kScale);
    const QColor onGray = screen.pixelColor(QPoint(314, 150) * kScale);
    QVERIFY2(onGray.red() - onBlack.red() > 40, qPrintable(onBlack.name() + onGray.name()));
    QVERIFY2(onGray.red() - onGray.blue() > 40, qPrintable(onGray.name()));

    drag(m_overlay, {200, 200}, {500, 200});
    const QImage drawn = exported();
    const QRect stroke(QPoint(200, 200 - width / 2) - kSelection.topLeft(), QSize(300, width));
    const QString wrongStroke = wrongPixel(blank, drawn, stroke);
    QVERIFY2(wrongStroke.isEmpty(), qPrintable(wrongStroke));

    // 在荧光笔上再画直线，直线仍然用设定的颜色盖住下面的内容。
    const ToolSpec &line = toolSpec(Tool::Line);
    QVERIFY(openTool(line));
    drag(m_overlay, {350, 120}, {350, 280});
    QVERIFY(sameColor(mainColor(exported(), changedPixels(drawn, exported())), line.defaultStyle.color));
}

void CaptureTest::shiftLocksDirection()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    QVERIFY(openTool(toolSpecs()[tool]));
    variantButtons()[variant]->click();

    struct Direction {
        const char *name;
        QPoint pos;
        QPoint expected;
    };
    // 都从 start 开始拖到 pos，终点是 pos 在最近的方向上的垂足。
    const QPoint start(350, 230);
    const QList<Direction> directions{
        {"向右", {450, 250}, {450, 230}}, {"向左", {250, 210}, {250, 230}}, {"向上", {370, 130}, {350, 130}},
        {"向下", {330, 330}, {350, 330}}, {"右下", {450, 290}, {430, 310}}, {"左下", {290, 330}, {270, 310}},
        {"左上", {250, 170}, {270, 150}}, {"右上", {410, 130}, {430, 150}},
    };
    for (const auto &[name, pos, expected] : directions) {
        drag(m_overlay, start, expected);
        const QImage straight = exported();
        QTest::keyClick(m_overlay, Qt::Key_Backspace);

        // 画的时候按住 Shift。
        drag(m_overlay, start, pos, Qt::ShiftModifier);
        QVERIFY2(exported() == straight, name);
        // 画完后按住 Shift 拖端点，方向以另一个端点为准。按在离端点中心 3 像素的地方也一样。
        drag(m_overlay, expected, start + QPoint(40, 60));
        QVERIFY2(exported() != straight, name);
        const QPoint grab(3, 0);
        drag(m_overlay, start + QPoint(40, 60) + grab, pos + grab, Qt::ShiftModifier);
        QVERIFY2(exported() == straight, name);
        // 拖起点时以终点为准。
        drag(m_overlay, start, start + QPoint(40, 60));
        drag(m_overlay, start + QPoint(40, 60), expected + start - pos, Qt::ShiftModifier);
        QVERIFY2(exported() == straight, name);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void CaptureTest::shiftCanChangeWhileDragging()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const QPoint start(200, 200);
    const QPoint pos(400, 230);
    QVERIFY(openTool(toolSpecs()[tool]));
    variantButtons()[variant]->click();
    drag(m_overlay, start, pos);
    const QImage free = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    drag(m_overlay, start, {pos.x(), start.y()});
    const QImage straight = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 鼠标停着不动，按下和松开 Shift 立刻生效。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, start);
    QTest::mouseMove(m_overlay, pos);
    QTest::keyPress(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), straight);
    QTest::keyRelease(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), free);
    QTest::keyPress(m_overlay, Qt::Key_Shift);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, Qt::ShiftModifier, pos);
    // 松开鼠标后画完了，再松开 Shift 不影响它。
    QTest::keyRelease(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), straight);
    QTest::keyClick(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), straight);
}

void CaptureTest::clickDrawsNothing()
{
    const QImage blank = exported();
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, kSelection.center());
        m_overlay->grab();
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, kSelection.center());
        QCOMPARE(exported(), blank);
    }
}

void CaptureTest::savedStylesStayReadable()
{
    // 用户的设置文件里存着工具名和样式序号。已有的行不能改名、删除或调换顺序，新样式只能加在后面。
    const QList<std::pair<QString, QStringList>> published{
        {"arrow", {":/icons/arrow.svg", ":/icons/arrow-tapered.svg"}},
        {"line", {":/icons/line.svg", ":/icons/line-wavy.svg"}},
        {"highlighter", {":/icons/highlighter.svg"}},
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

void CaptureTest::panelsKeepShortcutsWorking()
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
        // 面板里的控件拿走键盘焦点后，Esc、回车、delete 就到不了截图窗口。
        for (const auto *widget : m_overlay->findChildren<QWidget *>()) {
            if (widget->window() == m_overlay)
                QVERIFY2(widget->focusPolicy() == Qt::NoFocus, widget->metaObject()->className());
        }
    }
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
    QVERIFY(previousAppRestored);
}

void CaptureTest::panelsFitAfterSwitchingTools()
{
    // 每种工具画一个粗细不同的标注，上下排开。
    const auto start = [](int i) { return QPoint(200, 120 + i * 30); };
    for (int i = 0; i < toolSpecs().size(); ++i) {
        QVERIFY(openTool(toolSpecs()[i]));
        propertyBar()->findChild<QSlider *>()->setValue(5 + i);
        drag(m_overlay, start(i), start(i) + QPoint(200, 0));
    }
    // 点选另一种标注时，二级菜单一直开着，原地换成另一种工具的按钮。
    for (int i = 0; i < toolSpecs().size(); ++i) {
        QTest::mouseClick(m_overlay, Qt::LeftButton, {}, start(i) + QPoint(100, 0));
        // 没有主动显示的按钮在这之后才显示，菜单的尺寸要已经算上它们。
        QCoreApplication::processEvents();
        QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 5 + i);
        QVERIFY(propertyBar()->isVisible());
        QCOMPARE(propertyBar()->size(), propertyBar()->sizeHint());
        QCOMPARE(propertyBar()->geometry().right(), toolbar()->geometry().right());
        QVERIFY(m_overlay->rect().contains(propertyBar()->geometry()));
        QVERIFY(!propertyBar()->geometry().intersects(toolbar()->geometry()));
    }
}

void CaptureTest::panelGapsIgnoreClicks()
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
    QVERIFY(openTool(toolSpec(Tool::Line)));
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage selected = shown();
    for (QWidget *panel : QList<QWidget *>{toolbar(), propertyBar()}) {
        const QList<QPoint> points = gaps(panel);
        QVERIFY(points.size() > 10);
        for (const QPoint &point : points)
            QTest::mouseClick(panel, Qt::LeftButton, {}, point);
        drag(panel, points.first(), panel->mapFrom(m_overlay, QPoint(300, 200)));
        QCOMPARE(shown(), selected);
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

void CaptureTest::defaultColorCanBeChosenAgain()
{
    const QImage blank = exported();
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        for (const auto &[button, expected] :
             {std::pair(1, QColor(0x00, 0xb4, 0x2a)), std::pair(0, spec.defaultStyle.color)}) {
            QTest::mouseClick(colorButtons()[button], Qt::LeftButton);
            QCOMPARE(colorButtons()[button]->toolTip(), expected.name());
            drag(m_overlay, {200, 150}, {420, 260});
            const QColor color = mainColor(exported(), changedPixels(blank, exported()));
            QVERIFY2(sameColor(color, expected), qPrintable("导出的颜色是 " + color.name()));
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
        }
    }
}

void CaptureTest::typedColorIsExported()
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

void CaptureTest::colorCanBePickedFromGradient()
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

QList<QAbstractButton *> CaptureTest::colorButtons() const
{
    QList<QAbstractButton *> buttons =
        propertyBar()->findChild<ui::ColorControl *>()->findChildren<QAbstractButton *>();
    std::ranges::sort(buttons, {}, &QWidget::x);
    return buttons;
}

QWidget *CaptureTest::openColorPicker() const
{
    QTest::mouseClick(colorButtons().last(), Qt::LeftButton);
    return QApplication::activePopupWidget();
}

void CaptureTest::wheelChangesWidth_data()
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

void CaptureTest::wheelChangesWidth()
{
    QFETCH(int, pixels);
    QFETCH(int, angle);
    QFETCH(Qt::ScrollPhase, phase);
    QFETCH(bool, inverted);
    QFETCH(int, change);
    const QPointF pos = kSelection.center();
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        const auto *slider = propertyBar()->findChild<QSlider *>();
        const int before = slider->value();
        QWheelEvent event(pos, m_overlay->mapToGlobal(pos), {0, pixels}, {0, angle}, Qt::NoButton, Qt::NoModifier,
                          phase, inverted);
        QApplication::sendEvent(m_overlay, &event);
        QCOMPARE(slider->value() - before, change);
    }
}

void CaptureTest::drawingCursorShowsWidthAndColor()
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
        const auto &[color, width, variant] = spec.defaultStyle;
        QVERIFY(openTool(spec));
        QTest::mouseMove(m_overlay, blank);
        QVERIFY2(showsDot(spec, width, color), qPrintable(spec.name));
        // 系统按图片的色彩空间显示指针，要和截图画面一致，否则颜色会有偏差。
        QCOMPARE(m_overlay->cursor().pixmap().toImage().colorSpace(), QColorSpace(QColorSpace::DisplayP3));

        // 圆点的上下左右各有一条短线。
        const QImage after = shownWithCursor(blank);
        const int dotEdge = (width / 2 + 1) * kScale;
        for (int quarter = 0; quarter < 4; ++quarter) {
            const QRect right(dotEdge, -3, 12 * kScale, 6);
            const QRect strip = QTransform().rotate(90 * quarter).mapRect(right).translated(blank * kScale);
            QVERIFY2(after.copy(strip) != withoutCursor.copy(strip), qPrintable(spec.name));
        }

        // 鼠标停着不动时滚动滚轮，圆点跟着变。
        scroll(3);
        QVERIFY2(showsDot(spec, width + 3, color), qPrintable(spec.name));

        // 在二级菜单里改了样式，鼠标回到截图上时已经是新的。
        QTest::mouseClick(colorButtons()[1], Qt::LeftButton);
        propertyBar()->findChild<QSlider *>()->setValue(annotation::kMaxWidth);
        QTest::mouseMove(m_overlay, blank);
        const QColor green(0x00, 0xb4, 0x2a);
        QVERIFY2(showsDot(spec, annotation::kMaxWidth, green), qPrintable(spec.name));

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
        QVERIFY2(showsOnlyLines(), qPrintable(spec.name));
        QTest::keyPress(m_overlay, Qt::Key_Shift);
        QVERIFY2(showsOnlyLines(), qPrintable(spec.name));
        QTest::keyRelease(m_overlay, Qt::Key_Shift);
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, end);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void CaptureTest::cursorIsKeptWhileMoving()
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

void CaptureTest::onlyOneScreenHasSelection()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    CaptureOverlay *second = nullptr;
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *overlay = qobject_cast<CaptureOverlay *>(window); overlay && overlay != m_overlay)
            second = overlay;
    }
    QVERIFY(second);
    drag(m_overlay, {100, 80}, {400, 300});
    QVERIFY(m_overlay->hasSelection());
    drag(second, {100, 80}, {400, 300});
    QVERIFY(second->hasSelection());
    QVERIFY(!m_overlay->hasSelection());
}

void CaptureTest::copyAndSave()
{
    const QImage image = exported();
    QSignalSpy copied(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(copied.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);

    openWithSelection();
    QTemporaryDir directory;
    const QString path = directory.filePath("截图.png");
    bool overlayHidden = false;
    saveWith([&](QFileDialog *dialog) {
        overlayHidden = !m_overlay->isVisible();
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QVERIFY(overlayHidden);
    QImage saved = QImage(path).convertToFormat(image.format());
    saved.setDevicePixelRatio(kScale);
    QCOMPARE(saved, image);
    QCOMPARE(saved.colorSpace(), image.colorSpace());
    QCOMPARE(saved.dotsPerMeterX(), image.dotsPerMeterX());
}

void CaptureTest::saveCanBeCanceledOrFail()
{
    QTemporaryDir directory;
    QSignalSpy canceled(m_session.get(), &CaptureSession::finished);
    saveWith([](QFileDialog *dialog) { dialog->reject(); });
    QCOMPARE(canceled.count(), 1);
    QVERIFY(!QSettings().contains("output/lastSaveDirectory"));

    openWithSelection();
    QSignalSpy failed(m_session.get(), &CaptureSession::finished);
    QFile::setPermissions(directory.path(), QFile::ReadOwner | QFile::ExeOwner);
    QString warning;
    saveWith([&](QFileDialog *dialog) {
        dialog->selectFile(directory.filePath("截图.png"));
        // 对话框关闭后写文件失败，弹出警告。
        QTimer::singleShot(100, this, [&] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            warning = box->text();
            box->close();
        });
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QFile::setPermissions(directory.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QCOMPARE(warning, "无法保存截图");
    QCOMPARE(failed.count(), 1);
}

void CaptureTest::saveWith(const std::function<void(QFileDialog *)> &finish)
{
    // 保存对话框会一直等到用户操作，所以先安排好怎样结束它。
    QTimer::singleShot(0, this, [&] { finish(qobject_cast<QFileDialog *>(QApplication::activeModalWidget())); });
    QTest::keySequence(m_overlay, QKeySequence::Save);
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("StasisE2E");
    QCoreApplication::setApplicationName("StasisE2E");
    CaptureTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "e2e.moc"
