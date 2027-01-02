#pragma once

// 用自己生成的截图画面打开真实的截图界面，发送鼠标和键盘事件，检查导出的图片和界面状态。
// 在 Qt 的离屏模式下运行，不显示窗口，也不接触系统剪贴板和用户设置。
// src/app 只检查菜单栏图标的菜单，不覆盖 src/platform：截屏、权限、全局快捷键、真实的窗口层级要运行 Stasis.app 检查。

#include "support/Fakes.h"
#include "support/Frames.h"

#include "capture/AnnotationView.h"
#include "capture/CaptureHistory.h"
#include "capture/CaptureOverlay.h"
#include "capture/CaptureSession.h"
#include "capture/CaptureToolbar.h"
#include "capture/GlobalShortcuts.h"
#include "capture/PinnedImage.h"
#include "capture/PropertyBar.h"
#include "capture/ScreenshotArchive.h"
#include "capture/Shortcuts.h"
#include "capture/Tools.h"
#include "collage/CollageWindow.h"
#include "platform/GlobalHotkey.h"
#include "platform/Translation.h"
#include "settings/SettingsWindow.h"
#include "trim/TrimWindow.h"
#include "ui/Appearance.h"
#include "ui/FontBox.h"
#include "ui/NumberField.h"
#include "ui/Panel.h"
#include "ui/PanelShadow.h"
#include "ui/ToolTip.h"
#include "update/Updater.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QListWidget>
#include <QSemaphore>
#include <QSlider>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QThreadPool>
#include <QToolButton>
#include <QWindow>

#include <qpa/qplatformnativeinterface.h>
#include <qpa/qplatformwindow.h>

#include <climits>
#include <memory>

// 快捷键在运行测试的系统上的写法，text 是 macOS 上的写法。
QString nativeKeys(QString text);

// 让程序不能在文件夹里新建文件，或者恢复。
void setWritable(const QString &directory, bool writable);

// 记录三件事：没有先设置层级就显示的窗口，浮岛样式里没有阴影的面板，以及每个截图窗口连同里面的控件重绘过的范围。
class WindowMonitor : public QObject {
public:
    QStringList unprepared;
    QStringList unshadowed;
    QHash<QWidget *, QRegion> painted;
    bool updated = false;

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::UpdateRequest) {
            if (qobject_cast<const AnnotationView *>(object)) {
                updated = true;
            } else if (qobject_cast<QWindow *>(object)) {
                for (const QWidget *window : QApplication::topLevelWidgets()) {
                    if (window->windowHandle() == object && qobject_cast<const AnnotationView *>(window))
                        updated = true;
                }
            }
            return false;
        }
        auto *widget = qobject_cast<QWidget *>(object);
        if (!widget)
            return false;
        if (event->type() == QEvent::Paint && qobject_cast<AnnotationView *>(widget->window())) {
            const QPoint offset = widget->mapTo(widget->window(), QPoint());
            painted[widget->window()] |= static_cast<QPaintEvent *>(event)->region().translated(offset);
        }
        // 拼图窗口是普通的窗口，面板嵌在窗口里面。
        if (event->type() == QEvent::Show && ui::isPanel(widget) && ui::panelTheme() == ui::PanelTheme::Island
            && !ui::hasPanelShadow(widget) && !qobject_cast<collage::CollageWindow *>(widget->window()))
            unshadowed.append(QString("%1 里的 %2 %3")
                                  .arg(widget->window()->metaObject()->className(), widget->metaObject()->className(),
                                       widget->objectName()));
        // 最小化以后恢复时，显示的通知来自系统，层级还是原来的。
        if (event->type() == QEvent::Show && !event->spontaneous() && widget->isWindow()
            && !qobject_cast<QDialog *>(widget) && !belongsToSettings(widget) && !preparedWindows.remove(widget))
            unprepared.append(widget->metaObject()->className());
        return false;
    }

private:
    // 设置窗口是普通的窗口，从里面展开的列表会显示在它上面。
    static bool belongsToSettings(const QWidget *widget)
    {
        const QWidget *parent = widget->parentWidget();
        return parent && qobject_cast<settings::SettingsWindow *>(parent->window());
    }
};

// 占住后台线程，销毁或 release() 之前后台的工作一直做不完。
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

void drag(QWidget *widget, const QPoint &from, const QPoint &to, Qt::KeyboardModifiers modifiers = {});

// 按住 widget 的正中拖动 offset。widget 可能跟着鼠标移动，所以按屏幕上的位置发送事件。
void dragBy(QWidget *widget, const QPoint &offset, Qt::MouseButton button = Qt::LeftButton);

// 移动鼠标，不按键。QTest::mouseMove() 移到和上次相同的位置时不发送事件。
void hover(QWidget *widget, const QPoint &pos);

// 截图窗口里的 panel 正下方、有阴影的地方。
QPoint belowPanel(const QWidget *panel);

// 白色画面的截图窗口里，pos 比选区外面没有阴影的地方暗多少。
int shadowAt(CaptureOverlay *overlay, const QPoint &pos);

// 和用户双击时一样发送完整的事件，QTest::mouseDClick() 只发送其中一个。
void doubleClick(QWidget *widget, const QPoint &pos);

bool isShape(Tool tool);

// 点一下就放在那里的工具。拖动不决定它的大小或方向。
bool isPlacedByClick(Tool tool);

// 粗细对这种工具有没有作用。
bool hasWidth(const ToolSpec &spec);

// 空心和实心在二级菜单里的位置。
inline constexpr int kOutlined = 0;
inline constexpr int kFilled = 1;
// 条形码在马赛克的二级菜单里的位置。
inline constexpr int kBarcode = 2;

// 在主屏幕右边接上第二块屏幕，缩放是 200%，主屏幕是 100%。和 Windows 一样，每块屏幕的坐标从自己的左上角开始，
// 单位跟着缩放变。
class SecondScreen {
public:
    SecondScreen()
    {
        const QJsonObject second{{"name", "second"}, {"x", kLeft},        {"y", 0},   {"width", 1600},
                                 {"height", 1600},   {"logicalDpi", 192}, {"dpr", 1}, {"logicalBaseDpi", 96}};
        QJsonObject config = m_before;
        config["screens"] = QJsonArray{m_before["screens"].toArray().first(), second};
        // 和 Windows 一样，窗口换到另一块屏幕时马上通知程序。
        config["synchronousWindowSystemEvents"] = true;
        apply(config);
    }
    ~SecondScreen() { apply(m_before); }

    // 像系统那样把鼠标移到 pos，按着左键。pos 的单位是物理像素。
    static void moveMouse(QWidget *widget, const QPoint &pos, QEvent::Type type = QEvent::MouseMove)
    {
        QWindow *window = widget->windowHandle();
        const auto buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window, pos - place(widget).topLeft(), pos, buttons, button, type);
    }
    // 窗口占着哪些物理像素。
    static QRect place(const QWidget *widget) { return widget->windowHandle()->handle()->geometry(); }

    static constexpr int kLeft = 800;

private:
    using Interface = QPlatformNativeInterface;

    static Interface *interface() { return QGuiApplication::platformNativeInterface(); }
    template <typename Function> static Function function(const char *name)
    {
        return reinterpret_cast<Function>(interface()->nativeResourceForIntegration(name));
    }
    static void apply(const QJsonObject &config)
    {
        function<void (*)(const QJsonObject &, Interface *)>("setConfiguration")(config, interface());
    }

    const QJsonObject m_before = function<QJsonObject (*)(Interface *)>("configuration")(interface());
};

// 系统现在拿到的 window 的画面，不会为此重新绘制，也不包括窗口的不透明度。
QImage onDisplay(const QWidget *window);

void turnWheel(QWidget *widget, const QPoint &pos, int steps, Qt::KeyboardModifiers modifiers = {});

QString fileName(const QFileDialog *dialog);

// 交给 Fixture::answerDialogs()：点提示框里写着 choice 的按钮，把标题和说明分两行写进 shown。
std::function<void(QDialog *)> answerMessage(const QString &choice, QString *shown);

// 全部测试共同的部分：每个用例开始时打开一次截图，结束时检查并清理。下面的函数像用户那样操作界面。
class Fixture : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

protected:
    // 所有工具的所有样式。
    void everyVariant_data();
    // 选区的边、角和内部，以及拖动以后的选区。
    void selectionEdges_data();
    void open(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows = {},
              const std::function<void(CaptureSession *)> &start = &CaptureSession::start);
    // 默认用白色屏幕，测试像素马赛克时用渐变色，便于检查取色位置。
    void openWithSelection(const platform::ScreenFrame &frame = plainFrame());
    CaptureToolbar *toolbar() const { return m_view->findChild<CaptureToolbar *>(); }
    PropertyBar *propertyBar() const { return m_view->findChild<PropertyBar *>(); }
    QList<QToolButton *> variantButtons() const
    {
        return propertyBar()->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
    }
    // menu 里的颜色按钮，从左到右。最后一个打开选色面板。
    static QList<QAbstractButton *> colorButtons(const QWidget *menu);
    static QWidget *openColorPicker(const QWidget *menu);
    // 二级菜单里的。
    QList<QAbstractButton *> colorButtons() const { return colorButtons(propertyBar()); }
    QWidget *openColorPicker() const { return openColorPicker(propertyBar()); }
    // 打开二级菜单里的选色面板，输入 color 后按回车。
    void typeColor(const QString &color) const;
    // 打开保存对话框，按 finish 的方式结束它，等文件写完。
    void saveWith(const std::function<void(QFileDialog *)> &finish);
    // 像用户那样从工具栏打开工具。工具栏里没有这个工具时返回 false。
    bool openTool(const ToolSpec &spec);
    // 点马赛克的“智能打码”，不等它识别完。
    void startSmartMosaic();
    // 同上，等到识别完。
    void runSmartMosaic();
    // 智能打码按钮旁边的提示，没有时为空。
    QString smartMosaicStatus() const;
    // 截图窗口里二维码的圆点，都是正中的位置，从上到下。
    QList<QPoint> qrMarkers() const;
    // 二维码的内容面板，没有显示时为空。
    QWidget *qrCard() const;
    // 等 code 处出现圆点，再把鼠标移上去。返回有没有显示内容面板。
    bool openQrCard(const QPoint &code);
    // 用打开的工具从 from 拖到 to 画一个标注，坐标是屏幕上的位置。文字工具拖出的是空的框，还要输入内容再结束编辑。
    void draw(const ToolSpec &spec, const QPoint &from, const QPoint &to);
    // 正在编辑文字时的输入框，没有在编辑时为空。
    QTextEdit *textEditor() const;
    // 描边的三级菜单，没有展开时为空。
    QWidget *outlineMenu() const;
    ui::FontBox *fontBox() const { return propertyBar()->findChild<ui::FontBox *>(); }
    // 字体框展开的列表，没有展开时为空。
    QListWidget *fontList() const;
    // 二级菜单里显示下一个序号的输入框。
    ui::NumberField *nextNumberInput() const { return propertyBar()->findChild<ui::NumberField *>("nextNumber"); }
    void typeNextNumber(const QString &number);
    // 点“复制识别到的文字”，返回识别的结果。截图随之结束。
    QString recognizedText();
    // 把鼠标移到 widget 的正中，不点击。
    void pointAt(const QWidget *widget) const;
    // 逐个按下 text 里的键，交给当前接收按键的控件。
    void typeKeys(const QString &text) const;
    // 用输入法输入 text，可以是中文。
    void typeText(const QString &text);
    // 打开文字工具，点一下屏幕上的 pos，输入 text。
    void clickAndType(const QPoint &pos, const QString &text);
    // 打开矩形或圆形工具，选空心或实心，用一样的粗细。
    void openShape(Tool tool, int variant, int width = 4);
    // 用现在的工具拖出 rect，返回导出的图片，再删掉它。
    QImage drawnOnce(const QRect &rect);
    // 执行 action 前后，每块屏幕的截图窗口里不同的像素都重绘过。漏掉的像素在屏幕上是残影。
    bool repaintsEverythingChangedBy(const std::function<void()> &action);
    // 二级菜单里调聚光灯遮罩深浅的滑块。
    QSlider *dimmingSlider() const { return propertyBar()->findChildren<QSlider *>().last(); }
    // 按 , 键，换成上一张截图。
    void showEarlier() const { QTest::keyClick(m_overlay, Qt::Key_Comma); }
    // 按 . 键，换成下一张，最后是现在的画面。
    void showLater() const { QTest::keyClick(m_overlay, Qt::Key_Period); }
    // 收起打开的工具。
    void closeTool();
    // 现在打开的工具，没有打开时为空。
    QString openedTool() const;
    // 屏幕上的历史横条，没有打开时为空。
    static QWidget *historyStrip();
    // 打开设置窗口。
    void openSettings();
    // 打开设置窗口里的“快捷键”。
    void openShortcuts() { openSettingsPage(platform::tr("settings.shortcuts.title")); }
    // 设置窗口里名字是 name 的功能那一行。
    QWidget *shortcutRow(const QString &name) const;
    // 这一行的框里显示的文字。
    QString shownShortcut(const QString &name) const;
    // 这一行下面显示的问题，没有时为空。
    QString shortcutProblem(const QString &name) const;
    // 打开设置窗口，点左边菜单里的 name。
    void openSettingsPage(const QString &name);
    // 打开设置窗口里的 page，选 name。
    void chooseOption(const QString &page, const QString &name);
    void chooseAppearance(const QString &name) { chooseOption("通用", name); }
    // 打开着的页面里选中的选项，每组一个：先是排成一行的，再是下拉框里的。
    QStringList chosenOptions() const;
    // 第一组选中的那个。
    QString chosenOption() const { return chosenOptions().value(0); }
    // 设置窗口里显示着的一个勾选框，没有时为空。
    QCheckBox *settingsOption(const QString &name) const;
    // 打开拼图窗口，加入 images。已经开着时加在后面。
    void openCollage(const QList<QImage> &images = {});
    // 在拼图窗口里按快捷键，先交给正在输入的输入框。
    void pressInCollage(const QKeySequence &keys) const;
    // 拼图窗口里写着 text 的按钮或勾选框，没有显示时为空。
    QAbstractButton *collageButton(const QString &text) const;
    // 拼图窗口左边的图片列表，坐标从看得见的部分的左上角算起。
    QWidget *collageList() const;
    // 中间的画布，同上。
    QWidget *collageCanvas() const;
    // 画布里 solidPicture() 显示在哪里。
    QRect shownInCollage(const QColor &color) const;
    // 按 ⌘C 复制拼图，返回剪贴板里的图片。
    QImage copiedCollage() const;
    // 拼图窗口里名字是 name 的数字框。
    ui::NumberField *collageField(const QString &name) const
    {
        return collage::collageWindow()->findChild<ui::NumberField *>(name);
    }
    // 点拼图窗口里的数字框 name，逐个输入 number 里的数字，光标仍然在里面。
    void typeInCollage(const QString &name, const QString &number) const;
    // 点拼图窗口右边写着 text 的按钮或勾选框。
    void clickInCollage(const QString &text) const;
    // 点 parent 里写着 text 的按钮。
    void clickPushButton(const QWidget *parent, const QString &text) const;
    // 点设置窗口里名字是 name 的标签。
    void openTab(const QString &name) const;
    // 现在看得到 name 这一行。
    bool showsShortcut(const QString &name) const { return shortcutRow(name)->isVisible(); }
    // 打开 name 所在的标签页，点一下它的框，等它开始接收按键。
    void startChanging(const QString &name) const;
    // 同上，再按下新的快捷键。
    void changeShortcut(const QString &name, Qt::Key key, Qt::KeyboardModifiers modifiers = {}) const;
    // 现在注册着的全局快捷键，没有注册时为空。
    QKeySequence registeredShortcut(const Command &command) const
    {
        return m_globalShortcuts.hotkey(command)->shortcut();
    }
    ui::NumberField *cornerRadiusInput() const { return propertyBar()->findChild<ui::NumberField *>("cornerRadius"); }
    QImage exported() const { return m_overlay->selectedImage(); }
    // 屏幕上的贴图，按固定的先后排列。
    QList<PinnedImage *> pins() const;
    // 框选 selection 并把它固定在屏幕上，返回贴图。
    PinnedImage *pinSelection(const platform::ScreenFrame &frame, const QRect &selection = kSelection);
    // 按住贴图上的 from 拖动 offset。贴图会跟着鼠标移动，所以按屏幕上的位置发送事件。
    void dragPin(PinnedImage *pin, const QPoint &from, const QPoint &offset,
                 Qt::KeyboardModifiers modifiers = {}) const;
    // 打开贴图的右键菜单，选名字是 text 的一项。
    void choosePinMenu(PinnedImage *pin, const QString &text) const;
    // 从右键菜单复制贴图，返回剪贴板里的图片。
    QImage copiedPin(PinnedImage *pin) const;
    // 从右键菜单开始标注贴图，之后的工具栏和画标注的操作都在贴图上进行。
    void annotatePin(PinnedImage *pin);
    // 在正在画标注的窗口里，点屏幕上的 pos。
    void clickView(const QPoint &pos) const
    {
        QTest::mouseClick(m_view, Qt::LeftButton, {}, m_view->mapFromGlobal(pos));
    }
    // 正在画标注的窗口里，widget 在屏幕上的位置。
    static QRect onScreen(const QWidget *widget) { return {widget->mapToGlobal(QPoint()), widget->size()}; }
    // Retina 屏幕上看到的贴图，坐标是物理像素。
    QImage shownPin(PinnedImage *pin) const;
    // 框选 selection 并进入长截图，网页送出第一帧。
    void startLongCapture(const ScrollingPage &page, const QRect &selection = kSelection);
    // bar 里名字是 text 的按钮，没有时为空。
    static QToolButton *buttonIn(const QWidget *bar, const QString &text);
    // 点 bar 里名字是 text 的按钮。
    void clickButton(const QWidget *bar, const QString &text) const;
    // 工具栏里的撤销、重做按钮现在能不能点。
    bool canUndo() const { return isButtonEnabled("撤销"); }
    bool canRedo() const { return isButtonEnabled("重做"); }
    bool isButtonEnabled(const QString &text) const;
    // 滚动截取时屏幕上的窗口，没有显示时为空。
    CaptureToolbar *scrollToolbar() const;
    QWidget *scrollWindow(const QString &name) const;
    // 停止滚动截取，回到截图窗口，返回导出的长图。
    QImage stoppedLongCapture() const;
    // 框选 selection，进入录屏，再点 options 里的按钮。
    void openRecorder(const QStringList &options = {}, const QRect &selection = kSelection);
    // 之后弹出的对话框依次用 answers 回答。
    void answerDialogs(QList<std::function<void(QDialog *)>> answers);
    // 录屏现在显示的工具栏，没有时为空。
    CaptureToolbar *recordingBar() const;
    // 屏幕上围着 panel 的阴影窗口，没有时为空。
    static QWidget *shadowWindow(const QWidget *panel);
    // 那个窗口在 panel 的坐标 pos 处有多浓（0 到 255），没有窗口时是 -1。
    static int windowShadowAt(const QWidget *panel, const QPoint &pos);
    // 点开设置里的下拉框，返回展开的菜单。
    static QMenu *openList(QComboBox *box);
    // 录屏范围的边框。
    QWidget *recordingFrame() const;
    // 在屏幕的 pos 按下鼠标时，能调整录屏范围的窗口。为空时点击交给下面的程序。
    QWidget *recordingEdge(const QPoint &pos) const;
    // 点 bar 里的 text，关掉随后弹出的对话框。choice 是对话框里要点的按钮，返回对话框的标题。
    QString clickAndAnswer(const QString &text, const QString &choice);
    CaptureOverlay *secondOverlay() const;
    // overlay 上的放大镜，没有显示时为空。
    QWidget *magnifier(const CaptureOverlay *overlay) const;
    // 放大镜里现在显示的一行字，name 是 coordinates 或 color。
    QString magnifierText(const QString &name) const;
    // 把真实的鼠标指针放到 widget 的 pos，按住左键。之后可以用按键移动它。
    void pressMouse(QWidget *widget, const QPoint &pos, Qt::KeyboardModifiers modifiers = {}) const;
    // 在指针现在的位置松开。
    void releaseMouse(QWidget *widget) const;
    // 按 count 次 key，交给 widget 所在的窗口。
    void tapKey(QWidget *widget, Qt::Key key, int count = 1, Qt::KeyboardModifiers modifiers = {}) const;
    // 不等目标稳定，跳到预览框过渡动画的 time 毫秒处，默认直接到最后。
    void skipMotion(int time = INT_MAX) const;
    // 把 root（为空时为全部顶层窗口）里正在播的界面过渡动画推进到结束，不动预览框。
    static void finishFades(QObject *root = nullptr);
    // root 里正在播的名叫 name 的动画，没有时为空。
    static QVariantAnimation *runningAnimation(const QObject *root, const QString &name);
    // 截图窗口里现在没有压暗的范围，也就是预览框框住的内容，单位是逻辑像素。只用于白色画面。
    QRect shownArea() const;
    // 同上，过渡动画播完以后的。
    QRect brightArea() const
    {
        skipMotion();
        return shownArea();
    }
    // 用户在 Retina 屏幕上看到的截图窗口，坐标是物理像素。不包括鼠标指针。
    QImage shown() const;
    // shown() 加上停在 mouse 的指针。只有画标注时的准星是图片，其他指针由系统画，这里看不到。
    QImage shownWithCursor(const QPoint &mouse) const;

    // 设置和录屏的临时文件都放在这里，测试完一起删除。
    QTemporaryDir m_dataDir;
    // 设置里录屏保存到的文件夹，每个用例开始时是空的。
    const QString m_recordingDir = m_dataDir.filePath("录好的");
    // 设置里直接保存图片的文件夹，每个用例开始时是空的。
    const QString m_imageDir = m_dataDir.filePath("存好的");
    WindowMonitor m_monitor;
    std::unique_ptr<ui::ToolTip> m_toolTip;
    // 截图时能接着改的截图，每个用例开始时是空的。
    CaptureHistory m_history;
    // 历史截图存在哪个文件夹，每个用例开始时是空的。
    const QString m_archiveDir = m_dataDir.filePath("历史截图");
    std::unique_ptr<ScreenshotArchive> m_archive;
    std::unique_ptr<CaptureSession> m_session;
    // 第一块屏幕的截图窗口。
    CaptureOverlay *m_overlay = nullptr;
    // 正在画标注的窗口：第一块屏幕的截图窗口，或者贴图。
    AnnotationView *m_view = nullptr;
    GlobalShortcuts m_globalShortcuts;
    std::unique_ptr<update::Updater> m_updater;
    std::unique_ptr<settings::SettingsWindow> m_settings;
};

// 全部测试类，main() 按名字运行其中一个。
using TestFactory = std::unique_ptr<Fixture> (*)();
QMap<QString, TestFactory> &registeredTests();

// 每个测试文件登记自己的测试类。
template <typename Test> bool registerTest()
{
    registeredTests().insert(Test::staticMetaObject.className(),
                             []() -> std::unique_ptr<Fixture> { return std::make_unique<Test>(); });
    return true;
}
