// 用自己生成的截图画面打开真实的截图界面，发送鼠标和键盘事件，检查导出的图片和界面状态。
// 在 Qt 的离屏模式下运行，不显示窗口，也不接触系统剪贴板和用户设置。
// 不覆盖 src/app 和 src/platform：截屏、权限、全局快捷键、真实的窗口层级要运行 Stasis.app 检查。

#include "annotation/Style.h"
#include "capture/AnnotationView.h"
#include "capture/CaptureHistory.h"
#include "capture/CaptureOverlay.h"
#include "capture/CaptureSession.h"
#include "capture/CaptureToolbar.h"
#include "capture/CopiedScreenshot.h"
#include "capture/GlobalShortcuts.h"
#include "capture/PinnedImage.h"
#include "capture/PropertyBar.h"
#include "capture/Shortcuts.h"
#include "capture/Tools.h"
#include "platform/ContentDetection.h"
#include "platform/FontNames.h"
#include "platform/GlobalHotkey.h"
#include "platform/HttpRequest.h"
#include "platform/ImageWriting.h"
#include "platform/KeyPresses.h"
#include "platform/LoginItem.h"
#include "platform/OutsideClicks.h"
#include "platform/ScreenCapture.h"
#include "platform/ScreenRecording.h"
#include "platform/UpdateInstaller.h"
#include "platform/WindowDetection.h"
#include "platform/Windowing.h"
#include "settings/SettingsWindow.h"
#include "ui/Appearance.h"
#include "ui/ColorControl.h"
#include "ui/Colors.h"
#include "ui/FontBox.h"
#include "ui/NumberField.h"
#include "ui/ShortcutField.h"
#include "ui/ToolTip.h"
#include "update/Updater.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColorSpace>
#include <QColorTransform>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCryptographicHash>
#include <QCursor>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHash>
#include <QImageReader>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRandomGenerator>
#include <QRawFont>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSemaphore>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCharFormat>
#include <QTextEdit>
#include <QTextLayout>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QWindow>

#include <BitMatrix.h>
#include <mkvparser/mkvparser.h>
#include <mkvparser/mkvreader.h>
#include <qrcode/QRWriter.h>

#include <private/qguiapplication_p.h>
#include <private/qhighdpiscaling_p.h>
#include <qpa/qplatformnativeinterface.h>
#include <qpa/qplatformtheme.h>
#include <qpa/qplatformwindow.h>
#include <qpa/qwindowsysteminterface.h>

#include <algorithm>
#include <array>
#include <climits>
#include <functional>
#include <memory>
#include <numeric>
#include <utility>

#ifdef Q_OS_WIN
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

using namespace stasis;

namespace {

constexpr int kScale = 2;
constexpr QSize kScreenSize(800, 600);
constexpr QRect kSelection(100, 80, 500, 300);

// 2 倍屏上截的图每英寸有多少像素，写在图片里。Word 这类程序按它决定图片显示多大。
#ifdef Q_OS_WIN
constexpr int kImageDpi = 192;
#else
constexpr int kImageDpi = 144;
#endif

// 系统自带的字体。界面字体用来写屏幕上的文字，另外两种宋体用来检查中文名。
#ifdef Q_OS_WIN
const QString kInterfaceFont("Microsoft YaHei UI");
const QString kSongFont("SimSun");
const QString kSongName("宋体");
const QString kOtherSongFont("NSimSun");
const QString kOtherSongName("新宋体");
const QString kLatinFont("Georgia");
const QString kTwoWordFont("Lucida Console");
#else
const QString kInterfaceFont("PingFang SC");
const QString kSongFont("Songti SC");
const QString kSongName("宋体-简");
const QString kOtherSongFont("Songti TC");
const QString kOtherSongName("宋体-繁");
const QString kLatinFont("Helvetica");
const QString kTwoWordFont("Helvetica Neue");
#endif

// 快捷键在运行测试的系统上的写法，text 是 macOS 上的写法。
QString nativeKeys(QString text)
{
#ifdef Q_OS_WIN
    for (const auto &[symbols, names] :
         {std::pair("⌘、⌃ 或 ⌥", "Ctrl 或 Alt"), std::pair("⌃ ⌥ ", "Ctrl+Alt+"), std::pair("⌥ ⌘ ", "Ctrl+Alt+"),
          std::pair("⌃ ⌘ ", "Win+Ctrl+"), std::pair("⇧ ⌘ ", "Ctrl+Shift+"), std::pair("⌘ ", "Ctrl+"),
          std::pair("⇧ ", "Shift+"), std::pair("↵", "Return"), std::pair("⌫", "Backspace"), std::pair("↑", "Up"),
          std::pair("⎋", "Esc")})
        text.replace(symbols, names);
#endif
    return text;
}

// 让程序不能在文件夹里新建文件，或者恢复。
void setWritable(const QString &directory, bool writable)
{
#ifdef Q_OS_WIN
    // Windows 的只读属性对文件夹不起作用，要在权限里禁止所有人（S-1-1-0）新建文件和文件夹。
    QProcess process;
    process.start("icacls",
                  QStringList{QDir::toNativeSeparators(directory)}
                      + (writable ? QStringList{"/remove:d", "*S-1-1-0"} : QStringList{"/deny", "*S-1-1-0:(WD,AD)"}));
    QVERIFY(process.waitForFinished());
    QCOMPARE(process.exitCode(), 0);
#else
    const QFile::Permissions readable = QFile::ReadOwner | QFile::ExeOwner;
    QVERIFY(QFile::setPermissions(directory, writable ? readable | QFile::WriteOwner : readable));
#endif
}

// 准备好、还没显示的窗口。
QSet<const QWidget *> preparedWindows;
bool previousAppRestored = false;
bool keyboardReleased = false;
// 有没有让本程序成为前台程序。
bool appActivated = false;
// 有没有关闭其他程序弹出的菜单。
bool outsideMenusClosed = false;
// 关闭设置窗口以后，有没有回到用户上一个使用的程序。
bool frontLeft = false;
int cursorRefreshes = 0;

// 代替系统的浅色和深色外观。离屏模式不分深浅，也不理会程序选的外观。
class FakeAppearance : public QPlatformTheme {
public:
    static inline FakeAppearance *current = nullptr;

    FakeAppearance()
        : m_original(std::exchange(QGuiApplicationPrivate::platform_theme, this))
    {
        m_dark.setColor(QPalette::Accent, QColor(10, 132, 255));
        current = this;
    }
    ~FakeAppearance() override { QGuiApplicationPrivate::platform_theme = m_original; }

    // 用户在系统设置里换成 scheme。
    void changeSystem(Qt::ColorScheme scheme)
    {
        m_system = scheme;
        QWindowSystemInterface::handleThemeChange<QWindowSystemInterface::SynchronousDelivery>();
    }

    Qt::ColorScheme colorScheme() const override { return m_chosen == Qt::ColorScheme::Unknown ? m_system : m_chosen; }
    void requestColorScheme(Qt::ColorScheme scheme) override
    {
        m_chosen = scheme;
        QWindowSystemInterface::handleThemeChange<QWindowSystemInterface::SynchronousDelivery>();
    }
    const QPalette *palette(Palette type) const override
    {
        return type == SystemPalette && colorScheme() == Qt::ColorScheme::Dark ? &m_dark : m_original->palette(type);
    }
    const QFont *font(Font type) const override { return m_original->font(type); }
    QVariant themeHint(ThemeHint hint) const override { return m_original->themeHint(hint); }

private:
    QPlatformTheme *m_original = nullptr;
    QPalette m_dark{QColor(60, 60, 60), QColor(30, 30, 30)};
    Qt::ColorScheme m_system = Qt::ColorScheme::Light;
    // 程序选的，Unknown 是跟随系统。
    Qt::ColorScheme m_chosen = Qt::ColorScheme::Unknown;
};

// 长截图时正在进行的连续截取。
struct FakeStream : platform::ScreenStream {
    static inline FakeStream *current = nullptr;

    FakeStream(const QRect &area, std::function<void(const QImage &)> onFrame,
               std::function<void(const QString &)> onError)
        : area(area)
        , onFrame(std::move(onFrame))
        , onError(std::move(onError))
    {
        current = this;
    }
    ~FakeStream() override
    {
        if (current == this)
            current = nullptr;
    }

    QRect area;
    std::function<void(const QImage &)> onFrame;
    std::function<void(const QString &)> onError;
};

// 正在监听其他程序窗口上的鼠标中键和右键。
struct FakeOutsideClicks : platform::OutsideClickWatcher {
    static inline FakeOutsideClicks *current = nullptr;

    FakeOutsideClicks(std::function<void(Qt::MouseButton, const QPoint &)> onPress, const QRect &taken)
        : onPress(std::move(onPress))
        , taken(taken)
    {
        current = this;
    }
    ~FakeOutsideClicks() override
    {
        if (current == this)
            current = nullptr;
    }

    // 在屏幕上的 pos 按下 button。回调里可能停止监听，先留一份。
    static void press(Qt::MouseButton button, const QPoint &pos)
    {
        QVERIFY(current);
        reachedPage = button == Qt::LeftButton || !current->taken.contains(pos);
        const auto call = current->onPress;
        call(button, pos);
    }

    // 下面的程序有没有收到上一次点击。
    static inline bool reachedPage = false;

    std::function<void(Qt::MouseButton, const QPoint &)> onPress;
    QRect taken;
};

// 正在进行的录屏。画面和声音由测试送出，时间也由测试决定。
struct FakeRecording : platform::ScreenRecording {
    static inline FakeRecording *current = nullptr;
    // 结束时报告的错误。
    static inline QString error;

    FakeRecording(const platform::RecordingOptions &options, platform::RecordingHandlers handlers)
        : options(options)
        , handlers(std::move(handlers))
    {
        current = this;
    }
    ~FakeRecording() override { current = nullptr; }

    void finish(std::function<void(const QString &)> done) override
    {
        if (QFile file(options.mp4Path); !options.mp4Path.isEmpty() && file.open(QFile::WriteOnly))
            file.write("mp4");
        QTimer::singleShot(0, qApp, [done = std::move(done)] { done(error); });
    }

    // 送出 time 毫秒时的画面，返回录进视频的样子。
    static QImage send(QImage frame, qint64 time)
    {
        current->handlers.onFrame(frame, time);
        QCoreApplication::processEvents();
        return frame;
    }

    // 大小符合要求的白色画面。
    static QImage blank()
    {
        QImage frame(current->options.size, QImage::Format_RGB32);
        frame.fill(Qt::white);
        return frame;
    }

    platform::RecordingOptions options;
    platform::RecordingHandlers handlers;
};

// 代替浏览器打开网址。
class FakeBrowser : public QObject {
    Q_OBJECT

public:
    FakeBrowser()
    {
        for (const QString &scheme : {"http", "https"})
            QDesktopServices::setUrlHandler(scheme, this, "open");
    }
    ~FakeBrowser() override
    {
        for (const QString &scheme : {"http", "https"})
            QDesktopServices::unsetUrlHandler(scheme);
    }

    QList<QUrl> opened;

public slots:
    void open(const QUrl &url)
    {
        // 先回到原来的程序，浏览器才能留在最前面。
        QVERIFY(previousAppRestored);
        opened.append(url);
    }
};

// 正在监听按键。
struct FakeKeyPresses : platform::KeyPressWatcher {
    static inline FakeKeyPresses *current = nullptr;

    explicit FakeKeyPresses(std::function<void(QKeyCombination)> onPress)
        : onPress(std::move(onPress))
    {
        current = this;
    }
    ~FakeKeyPresses() override { current = nullptr; }

    std::function<void(QKeyCombination)> onPress;
};

// 有没有录屏时另外用到的权限，和用户会不会同意使用麦克风。
bool microphoneAllowed = false;
bool microphoneWillBeAllowed = false;
bool keyPressesAllowed = false;
// 有没有打开系统设置里的权限页面。
bool accessSettingsOpened = false;

// 上一次写成 AVIF 的图片。
QImage writtenAvif;

// 开机时会不会自动启动。
platform::LoginItem loginItemState = platform::LoginItem::Off;
// 用户在系统设置里关掉了，程序自己打不开。
bool loginItemDenied = false;
// 打开或关闭自动启动时为什么失败。
QString loginItemError;

// 其他程序的界面元素。程序什么时候回答由测试决定。
struct FakeFinder : platform::ElementFinder {
    static inline FakeFinder *current = nullptr;

    FakeFinder() { current = this; }
    ~FakeFinder() override
    {
        if (current == this)
            current = nullptr;
    }

    void find(const platform::ScreenWindow &window, const QPoint &pos,
              std::function<void(QList<QRect>)> callback) override
    {
        // 上一次还没有回答就又来问，慢的程序会越积越多。
        QVERIFY(!done);
        ++count;
        processId = window.processId;
        asked = pos;
        done = std::move(callback);
    }

    // 等到问程序的时候，回答：asked 处从最里层到最外层是 elements。
    void answer(const QList<QRect> &elements)
    {
        QVERIFY(QTest::qWaitFor([this] { return bool(done); }));
        std::exchange(done, nullptr)(elements);
    }

    int count = 0;
    qint64 processId = 0;
    QPoint asked;
    std::function<void(QList<QRect>)> done;
};

#ifndef Q_OS_WIN
// 系统能认出的电话和地址。Windows 上用的是真正的实现。
const QStringList kKnownContacts{"021-61234567", "上海市浦东新区世纪大道100号"};
#endif

// 正在进行的网络请求。收到的内容由测试决定。
struct FakeHttpRequest : platform::HttpRequest {
    static inline FakeHttpRequest *current = nullptr;

    FakeHttpRequest(const QUrl &url, std::function<void(const platform::HttpResponse &)> done,
                    std::function<void(qint64)> onProgress)
        : url(url)
        , done(std::move(done))
        , onProgress(std::move(onProgress))
    {
        current = this;
    }
    ~FakeHttpRequest() override
    {
        if (current == this)
            current = nullptr;
    }

    // 结束这个请求。之后可能又开始了新的，current 是新的那个。
    static void answer(const platform::HttpResponse &response)
    {
        QVERIFY(current);
        const auto call = std::exchange(current, nullptr)->done;
        call(response);
    }

    QUrl url;
    std::function<void(const platform::HttpResponse &)> done;
    std::function<void(qint64)> onProgress;
};

// 正在进行的更新。
struct FakeInstaller : platform::UpdateInstaller {
    static inline FakeInstaller *current = nullptr;
    // 现在的程序为什么不能更新，替换程序时为什么失败。
    static inline QString obstacle;
    static inline QString error;

    FakeInstaller(const QByteArray &package, const QString &version, std::function<void(const QString &)> done)
        : package(package)
        , version(version)
        , done(std::move(done))
    {
        // 临时文件放在同一个地方，上一次的要先清理完。
        QVERIFY(!current);
        current = this;
    }
    ~FakeInstaller() override { current = nullptr; }

    QString install(bool showsProgress) override
    {
        ++installs;
        progressShown = showsProgress;
        return error;
    }

    // 准备好了，或者因为 problem 失败。
    static void finish(const QString &problem = {})
    {
        QVERIFY(current);
        const auto call = current->done;
        call(problem);
    }

    QByteArray package;
    QString version;
    std::function<void(const QString &)> done;
    int installs = 0;
    bool progressShown = false;
};

// 被其他程序占用、不能再注册的全局快捷键。
QList<QKeySequence> takenHotkeys;
// 本程序已经注册的全局快捷键。和 macOS 一样，同一个不能注册两次。
QList<QKeySequence> registeredHotkeys;

} // namespace

// 测试用的平台实现，只记录调用。
namespace stasis::platform {

struct GlobalHotkey::Private {
    QKeySequence shortcut;
};

GlobalHotkey::GlobalHotkey(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Private>())
{
}

GlobalHotkey::~GlobalHotkey()
{
    registeredHotkeys.removeOne(d->shortcut);
}

bool GlobalHotkey::setShortcut(const QKeySequence &shortcut)
{
    registeredHotkeys.removeOne(std::exchange(d->shortcut, {}));
    if (shortcut.isEmpty() || (takenHotkeys + registeredHotkeys).contains(shortcut))
        return false;
    d->shortcut = shortcut;
    registeredHotkeys.append(shortcut);
    return true;
}

QKeySequence GlobalHotkey::shortcut() const
{
    return d->shortcut;
}

QKeySequence GlobalHotkey::shortcutOf(const QKeyEvent *event)
{
    const int key = event->key() == Qt::Key_Exclam ? int(Qt::Key_1) : event->key();
    return QKeyCombination(event->modifiers() & ~Qt::KeypadModifier, Qt::Key(key));
}

void showInFront(QWidget *window)
{
    preparedWindows.insert(window);
    window->show();
    window->activateWindow();
}

void leaveFront()
{
    frontLeft = true;
}

void prepareOverlayWindow(QWidget *window)
{
    preparedWindows.insert(window);
}

void prepareRecordingBar(QWidget *window)
{
    preparedWindows.insert(window);
}

void prepareRecordingEdge(QWidget *window)
{
    preparedWindows.insert(window);
}

void preparePinnedWindow(QWidget *window)
{
    preparedWindows.insert(window);
}

void releaseKeyboard(QWidget *)
{
    keyboardReleased = true;
}

void preparePopupWindow(QWidget *popup)
{
    preparedWindows.insert(popup);
}

void activateApp()
{
    appActivated = true;
}

void restorePreviousApp()
{
    previousAppRestored = true;
}

void refreshCursor()
{
    ++cursorRefreshes;
}

void moveCursor(const QPoint &pos)
{
    QCursor::setPos(pos);
}

QPointF positionOn(const QPointF &pos, const QScreen *screen)
{
    const QScreen *from = QGuiApplication::screenAt({qFloor(pos.x()), qFloor(pos.y())});
    return from ? QHighDpi::fromNativePixels(QHighDpi::toNativePixels(pos, from), screen) : pos;
}

std::unique_ptr<ScreenStream> startScreenStream(const QRect &area, std::function<void(const QImage &)> onFrame,
                                                std::function<void(const QString &)> onError)
{
    return std::make_unique<FakeStream>(area, std::move(onFrame), std::move(onError));
}

std::unique_ptr<OutsideClickWatcher> watchOutsideClicks(std::function<void(Qt::MouseButton, const QPoint &)> onPress,
                                                        const QRect &taken)
{
    return std::make_unique<FakeOutsideClicks>(std::move(onPress), taken);
}

std::unique_ptr<ScreenRecording> startScreenRecording(const RecordingOptions &options, RecordingHandlers handlers)
{
    return std::make_unique<FakeRecording>(options, std::move(handlers));
}

bool hasMicrophoneAccess()
{
    return microphoneAllowed;
}

void requestMicrophoneAccess(std::function<void(bool)> done)
{
    // 用户过一会儿才回答系统的提示。
    QTimer::singleShot(50, qApp, [done = std::move(done)] {
        microphoneAllowed = microphoneWillBeAllowed;
        done(microphoneAllowed);
    });
}

void openMicrophoneSettings()
{
    accessSettingsOpened = true;
}

std::unique_ptr<KeyPressWatcher> watchKeyPresses(std::function<void(QKeyCombination)> onPress)
{
    return std::make_unique<FakeKeyPresses>(std::move(onPress));
}

bool hasKeyPressAccess()
{
    return keyPressesAllowed;
}

void requestKeyPressAccess()
{
    accessSettingsOpened = true;
}

void closeOutsideMenus()
{
    outsideMenusClosed = true;
}

std::unique_ptr<ElementFinder> createElementFinder()
{
    return std::make_unique<FakeFinder>();
}

std::unique_ptr<HttpRequest> startHttpRequest(const QUrl &url, std::function<void(const HttpResponse &)> done,
                                              std::function<void(qint64)> onProgress)
{
    return std::make_unique<FakeHttpRequest>(url, std::move(done), std::move(onProgress));
}

bool writeAvif(const QImage &image, const QString &path)
{
    writtenAvif = image;
    QFile file(path);
    return file.open(QFile::WriteOnly) && file.write("avif") > 0;
}

LoginItem loginItem()
{
    return loginItemState;
}

QString setLoginItem(bool on)
{
    if (!loginItemError.isEmpty())
        return loginItemError;
    if (on && loginItemDenied) {
        loginItemState = LoginItem::Denied;
        return "Operation not permitted";
    }
    loginItemState = on ? LoginItem::On : LoginItem::Off;
    return {};
}

void openLoginItemSettings()
{
    accessSettingsOpened = true;
}

QString problemWithUpdating()
{
    return FakeInstaller::obstacle;
}

std::unique_ptr<UpdateInstaller> prepareUpdate(const QByteArray &package, const QString &version,
                                               std::function<void(const QString &)> done)
{
    return std::make_unique<FakeInstaller>(package, version, std::move(done));
}

#ifndef Q_OS_WIN
QList<TextRange> findContacts(const QString &text)
{
    QList<TextRange> found;
    for (const QString &contact : kKnownContacts) {
        if (const qsizetype from = text.indexOf(contact); from >= 0)
            found.append({from, contact.size()});
    }
    return found;
}
#endif

// 系统语言是简体中文时的几个名字，测试的结果和运行它的机器的语言无关。
QString localizedFontFamily(const QString &family)
{
    static const QHash<QString, QString> names{
        {"PingFang SC", "苹方-简"},
        {kSongFont, kSongName},
        {kOtherSongFont, kOtherSongName},
        // 有的字体在系统语言下的名字也是英文，只是写法不同。
        {"Courier New", "Courier N"},
    };
    return names.value(family, family);
}

} // namespace stasis::platform

namespace {

// 记录两件事：没有先设置层级就显示的窗口，以及截图窗口连同里面的控件重绘过的范围。
class WindowMonitor : public QObject {
public:
    QStringList unprepared;
    QRegion painted;

    bool eventFilter(QObject *object, QEvent *event) override
    {
        auto *widget = qobject_cast<QWidget *>(object);
        if (!widget)
            return false;
        if (event->type() == QEvent::Paint && qobject_cast<AnnotationView *>(widget->window())) {
            const QPoint offset = widget->mapTo(widget->window(), QPoint());
            painted |= static_cast<QPaintEvent *>(event)->region().translated(offset);
        }
        if (event->type() == QEvent::Show && widget->isWindow() && !qobject_cast<QDialog *>(widget)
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

// 灰色的画面，红字和白色描边都看得出来。
platform::ScreenFrame grayFrame()
{
    return makeFrame({}, [](int, int) { return qRgb(128, 128, 128); });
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

// 移动鼠标，不按键。QTest::mouseMove() 移到和上次相同的位置时不发送事件。
void hover(QWidget *widget, const QPoint &pos)
{
    QMouseEvent event(QEvent::MouseMove, pos, widget->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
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

// 两张图片的不同之处，完全一样时为空。
QString difference(const QImage &actual, const QImage &expected)
{
    if (actual.size() != expected.size())
        return QString("大小是 %1×%2，应该是 %3×%4")
            .arg(actual.width())
            .arg(actual.height())
            .arg(expected.width())
            .arg(expected.height());
    const QList<QPoint> pixels = changedPixels(expected, actual);
    if (pixels.isEmpty())
        return {};
    const auto [first, last] = std::ranges::minmax_element(pixels, {}, &QPoint::y);
    return QString("%1 个像素不同，在第 %2 到 %3 行").arg(pixels.size()).arg(first->y()).arg(last->y());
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

// 同一条曲线从不同的起点画出来，边缘的抗锯齿有细小差别，这里不算不同。
bool looksSame(const QImage &a, const QImage &b, int tolerance = 24)
{
    return a.size() == b.size() && std::ranges::all_of(changedPixels(a, b), [&](const QPoint &pixel) {
               const QColor first = a.pixelColor(pixel);
               const QColor second = b.pixelColor(pixel);
               return std::abs(first.red() - second.red()) <= tolerance
                   && std::abs(first.green() - second.green()) <= tolerance
                   && std::abs(first.blue() - second.blue()) <= tolerance;
           });
}

// 缩小以后比较，只看内容的位置、方向和颜色。画面缩放过，按新的大小重画的标注边缘更清晰。
bool looksAlike(const QImage &a, const QImage &b)
{
    const auto small = [](const QImage &image) {
        return image.scaled(image.size() / 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    return a.size() == b.size() && looksSame(small(a), small(b), 48);
}

bool isShape(Tool tool)
{
    return tool == Tool::Rectangle || tool == Tool::Ellipse || tool == Tool::Spotlight || tool == Tool::Mosaic;
}

// 点一下就放在那里的工具。拖动不决定它的大小或方向。
bool isPlacedByClick(Tool tool)
{
    return tool == Tool::Text || tool == Tool::Number;
}

// 粗细对这种工具有没有作用。
bool hasWidth(const ToolSpec &spec)
{
    return std::ranges::any_of(spec.variants, &ToolVariant::hasWidth);
}

// 空心和实心在二级菜单里的位置。
constexpr int kOutlined = 0;
constexpr int kFilled = 1;

// 鼠标停下来以后，最多等这么久就应该显示提示，单位是毫秒。
constexpr int kToolTipDelay = 2000;

// 长截图用的网页：屏幕上 kArea 里显示 page 的一部分，scroll 是滚动的位置，单位是物理像素。
struct ScrollingPage {
    static constexpr QRect kArea{60, 40, 680, 540};

    QImage page;
    QPoint scroll;
    // 画在网页上面、不跟着滚动的内容，坐标是物理像素。
    std::function<void(QPainter &)> paintFixed = [](QPainter &) { };

    explicit ScrollingPage(const QSize &size = {1360, 9000})
        : page(size, QImage::Format_RGB32)
    {
        page.fill(Qt::white);
        QPainter painter(&page);
        QRandomGenerator random(7);
        // 和真实网页一样大部分是空白，隔一段有几个字或一块颜色。
        for (int y = 10; y < size.height(); y += 44) {
            for (int x = 0; x < size.width(); x += 170) {
                painter.setPen(QColor::fromRgb(random.generate() & 0x7f7f7f));
                painter.drawText(QPoint(x + random.bounded(40), y + 20), QString::number(random.generate()));
            }
            if (random.bounded(4) == 0)
                painter.fillRect(random.bounded(size.width()), y, 60, 30, QColor::fromRgb(random.generate()));
        }
    }

    // 现在整块屏幕的画面。
    QImage screen() const
    {
        QImage image(kScreenSize * kScale, QImage::Format_RGB32);
        image.fill(Qt::darkGray);
        const QRect area(kArea.topLeft() * kScale, kArea.size() * kScale);
        QPainter painter(&image);
        painter.drawImage(area.topLeft(), page, QRect(scroll, area.size()));
        paintFixed(painter);
        painter.end();
        image.setDevicePixelRatio(kScale);
        image.setColorSpace(QColorSpace::DisplayP3);
        return image;
    }

    // 滚动到 position，每次滚动 step，每滚一次就像系统那样送出一帧。
    void scrollTo(const QPoint &position, int step = 90)
    {
        while (scroll != position) {
            const QPoint rest = position - scroll;
            scroll += QPoint(std::clamp(rest.x(), -step, step), std::clamp(rest.y(), -step, step));
            sendFrame();
        }
    }

    void sendFrame() const
    {
        const QRect area = FakeStream::current->area;
        QImage frame = screen().copy(QRect(area.topLeft() * kScale, area.size() * kScale));
        FakeStream::current->onFrame(frame);
    }

    // 网页的 area 范围，带有和截图一样的缩放比例。
    QImage content(const QRect &area) const
    {
        QImage image = page.copy(area);
        image.setDevicePixelRatio(kScale);
        return image;
    }

    // 选区 selection 在网页滚动到 position 时框住的内容。
    QRect visible(const QRect &selection, const QPoint &position) const
    {
        return QRect((selection.topLeft() - kArea.topLeft()) * kScale + position, selection.size() * kScale);
    }
};

} // namespace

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
    void rightClickGoesBack();
    void rightClickKeepsAnnotations();
    void reselectingKeepsAnnotations();
    void outsideClickExtendsSelection_data();
    void outsideClickExtendsSelection();
    void outsideClickIsNotADrag();
    void rightClickLeavesLongCapture();
    void rightClickLeavesScrolling_data();
    void rightClickLeavesScrolling();
    void rightClickKeepsLongImage();
    void doubleClickCopies();
    void everyVariantCanBeDrawnAndEdited_data();
    void everyVariantCanBeDrawnAndEdited();
    void everyVariantCanBeUndone_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void everyVariantCanBeUndone();
    void undoFollowsUserSteps();
    void newStepDiscardsRedo();
    void brushStrokesAreUndoneOneByOne();
    void maskDepthCanBeUndone();
    void typingCanBeUndone();
    void editedTextCanBeUndone();
    void undoIsClearedWithSelection();
    void longCaptureCanBeUndone();
    void pinAnnotationsCanBeUndone();
    void selectedAnnotationCanBeChanged_data() { draggedVariants_data(); }
    void selectedAnnotationCanBeChanged();
    void annotationOutsideSelectionCanBeMoved();
    void endpointsCanMeet();
    void highlighterKeepsTextReadable();
    void shiftLocksDirection_data();
    void shiftLocksDirection();
    void shiftCanChangeWhileDragging_data() { draggedVariants_data(); }
    void shiftCanChangeWhileDragging();
    void clickDrawsNothing();
    void shapeFillsDraggedArea_data();
    void shapeFillsDraggedArea();
    void shiftDrawsSquareOrCircle_data() { shapeFillsDraggedArea_data(); }
    void shiftDrawsSquareOrCircle();
    void shapeCanBeResized_data();
    void shapeCanBeResized();
    void shapeCanBeRotated_data() { shapeFillsDraggedArea_data(); }
    void shapeCanBeRotated();
    void rotationLeavesSelectionEdgesAlone();
    void insideOfOutlinedShapeCanBeDrawnOn();
    void smallShapeCanBeMoved();
    void filledShapeHasNoWidth();
    void cornerRadiusCanBeTyped();
    void cornerRadiusInputKeepsKeysToItself();
    void cornerRadiusCanBeDragged();
    void cornerRadiusIsSaved();
    void spotlightDimsTheRest_data();
    void spotlightDimsTheRest();
    void spotlightsShareOneMask();
    void maskDepthCanBeChanged();
    void maskComesAndGoesWithSpotlights();
    void insideOfSpotlightCanBeDrawnOn();
    void maskDepthIsSaved();
    void sliderIsFilledWithAccentColor();
    void arrowKeysFineTuneSlider_data();
    void arrowKeysFineTuneSlider();
    void mosaicRectangle();
    void mosaicBrush_data();
    void mosaicBrush();
    void noiseCoversOriginal();
    void noiseGridOnRetina();
    void blackNoiseUsesDarkGrays();
    void noiseAdaptsToLightness();
    void continuousMosaicStroke();
    void mosaicModeAfterReselecting();
    void mosaicSuppressesFineDetail();
    void mosaicKeepsMutedColors();
    void mosaicStaysPutWhenCropping();
    void mosaicSamplesSurroundings();
    void smartMosaicCoversPrivateContent();
    void smartMosaicLeavesOtherTextAlone();
#ifdef Q_OS_WIN
    void smartMosaicCoversContacts_data();
    void smartMosaicCoversContacts();
    void smartMosaicLeavesTextLikeContactsAlone();
#endif
    void smartMosaicCanBeCorrected();
    void clickingTextCoversItsLine();
    void smartMosaicReportsNothingFound_data();
    void smartMosaicReportsNothingFound();
    void smartMosaicWaitsForDrawing();
    void reselectingDiscardsSmartMosaic();
    void smartMosaicCoversWholeLongCapture();
    void smartMosaicFollowsPin();
    void qrCodeInSelectionIsMarked();
    void qrMarkersFollowSelection();
    void qrContentStaysOnScreen_data();
    void qrContentStaysOnScreen();
    void qrContentShowsWhileHovered();
    void qrContentCanBeCopied_data();
    void qrContentCanBeCopied();
    void qrLinkCanBeOpened_data();
    void qrLinkCanBeOpened();
    void longQrContentCanBeScrolled();
    void qrContentStandsOutFromButtons();
    void qrMarkerLeavesSelectionUsable();
    void qrMarkersHideWhileAnnotating();
    void toolbarCoversQrMarker();
    void qrMarkersFollowLongCapture();
    void panelsFollowAppearance();
    void openPanelsFollowAppearance();
    void toolTipsExplainButtons();
    void toolTipsGetOutOfTheWay_data();
    void toolTipsGetOutOfTheWay();
    void toolTipsKeepPanelsVisible();
    void toolTipsShowWholeText();
    void toolTipsFollowAppearance();
    void ownRulesCoverText();
    void ownRulesCanBeDeleted();
#ifdef Q_OS_WIN
    void ownRulesAreEasyToRead();
#endif
    void wrongRuleIsExplained_data();
    void wrongRuleIsExplained();
    void ownRulesScrollIntoView();
    void savedStylesStayReadable();
    void panelsKeepShortcutsWorking();
    void panelsFitAfterSwitchingTools();
    void propertyBarIsEvenlyPadded();
    void panelGapsIgnoreClicks();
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
    void textIsTypedAtClick();
    void textInDraggedBoxWraps();
    void textStaysInsideSelection_data();
    void textStaysInsideSelection();
    void draggedBoxIsKeptInsideSelection();
    void textMakesRoomAsItGrows();
    void textCanBeSelectedAndEditedAgain();
    void clickAfterTextOnlyDeselects();
    void blankTextIsDiscarded();
    void textBoxCanBeResized();
    void textKeepsEditingWhileStyleChanges();
    void outlineMenuOpensOnHover();
    void outlineMenuStaysWhileInUse();
    void outlineCanBeChanged();
    void fontCanBeChosen();
    void fontSearchIsFuzzy_data();
    void fontSearchIsFuzzy();
    void fontsHaveChineseNames();
    void fontListClosesWithoutChange();
    void fontListFitsOnScreen();
    void textKeysStayInEditor();
    void composingTextIsShown();
    void textEditingEndsWithSelection();
    void numbersCountUp();
    void numbersCanStartAnywhere();
    void numberInputKeepsKeysToItself();
    void numberingCanBeChosen_data();
    void numberingCanBeChosen();
    void numberingChangesSelectedAndLaterNumbers();
    void deletedNumberIsFilledIn();
    void undoGivesNumberBack();
    void numbersIgnoreOtherScreens();
    void numbersStayReadable();
    void onlyOneScreenHasSelection();
    void windowUnderMouseIsPreviewed();
    void previewShowsPositionAndSize();
    void elementUnderMouseIsPreviewed();
    void previewCanBeSelected();
    void previewDoesNotBlockDragging();
    void wheelChangesPreviewLevel();
    void tabSwitchesToWholeWindows();
    void slowProgramsDoNotBlockPreview();
    void fastAnswersDoNotFloodPrograms();
    void elementsAreLookedUpAgainWhileResting();
    void previewWorksOnEveryScreen();
    void previewGlidesBetweenTargets();
    void previewIgnoresPassedTargets();
    void clickSelectsWhatIsUnderMouse();
    void magnifierShowsPixelsUnderMouse_data();
    void magnifierShowsPixelsUnderMouse();
    void magnifierStaysOnScreen_data();
    void magnifierStaysOnScreen();
    void magnifierIsShownOnlyWhileSelecting();
    void colorCanBeCopied();
    void coordinatesCanBeRelative();
    void magnifierCanBeTurnedOff();
    void keysMoveMouse_data();
    void keysMoveMouse();
    void heldKeysKeepMoving();
    void keysStopAtScreenEdges();
    void keysAdjustSelection();
    void keysAdjustAnnotations_data();
    void keysAdjustAnnotations();
    void keysMoveSelectedText();
    void keysLeaveInputsAlone();
    void keysAdjustPins();
    void keysAdjustLongCapture();
    void longCaptureJoinsPage_data();
    void longCaptureJoinsPage();
    void longCaptureSkipsFixedParts();
    void longCaptureSurvivesFastScrolling();
    void longCaptureIgnoresAnimations();
    void longCapturePicksUpLateImages();
    void longCaptureEdgesCanBeDragged_data();
    void longCaptureEdgesCanBeDragged();
    void longCaptureEdgesStayInRange();
    void longCaptureEdgesFollowMouseOffScreen();
    void longCaptureCanSwitchDirection();
    void longCapturePanelsHaveBackground();
    void longCapturePreviewKeepsClear_data();
    void longCapturePreviewKeepsClear();
    void longCapturePreviewFollowsPage();
    void longCaptureCanBeAnnotated_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void longCaptureCanBeAnnotated();
    void longCaptureCanBePanned_data();
    void longCaptureCanBePanned();
    void longCaptureKeepsSelectionFixed();
    void longCaptureContinuesAfterAnnotating();
    void longCaptureKeepsEarlierAnnotations();
    void veryLongCaptureCanBeAnnotated();
    void longCaptureCanBeCopiedOrCanceled();
    void longCaptureReportsErrors();
    void longCaptureFreesOtherScreens();
    void recordingShowsLiveScreen();
    void recordingAreaCanBeAdjusted_data();
    void recordingAreaCanBeAdjusted();
    void recordingAreaStaysOnScreen();
    void recordingAreaFollowsMouseOffScreen();
    void keysAdjustRecordingArea();
    void recordingAreaIsFixedOnceStarted();
    void fullScreenRecordingIsNotAdjusted();
    void adjustedRecordingAreaIsKept();
    void recordingButtonsAreGrouped();
    void recordingButtonsAreAligned();
    void recordingCanBeLeft();
    void recordingCoversSelectionOrScreen_data();
    void recordingCoversSelectionOrScreen();
    void recordingSizeIsLimited_data();
    void recordingSizeIsLimited();
    void clicksAreShownInRecording_data();
    void clicksAreShownInRecording();
    void clicksCanBeHidden();
    void dentPushesScreenIn();
    void dentHasNoShadow();
    void keysAreShownInRecording();
    void manyKeysFitInRecording();
    void keysNeedAccess();
    void microphoneNeedsAccess_data();
    void microphoneNeedsAccess();
    void microphoneAnsweredAfterLeaving();
    void gifHasNoSound();
    void systemAudioIsRecorded();
    void gifPlaysRecording();
    void gifKeepsColors();
    void webmPlaysRecording();
    void recordingTimeIsShown();
    void recordingCanBeCopied();
    void recordingIsSaved();
    void recordingIsSavedElsewhereWhenFolderFails();
    void recordingFolderCanBeChanged();
    void recordingCanBeDiscarded();
    void menuBarIconShowsRecording();
    void interruptedRecordingIsKept();
    void failedRecordingIsReported_data();
    void failedRecordingIsReported();
    void recordingReturnsToPreviousApp();
    void recordingOptionsAreRemembered();
    void recordingStartsFromLongCapture();
    void pinAppearsInPlace_data();
    void pinAppearsInPlace();
    void middleClickPinsOnlySelection();
    void longCaptureCanBePinned_data();
    void longCaptureCanBePinned();
    void pinCanBeResized_data();
    void pinCanBeResized();
    void pinIsSharpAtFractionalScale_data();
    void pinIsSharpAtFractionalScale();
    void pinFollowsWindowMovedBySystem_data();
    void pinFollowsWindowMovedBySystem();
    void pinSizeIsLimited();
    void pinCanBeMoved();
    void pinFollowsMouseAcrossScreens_data();
    void pinFollowsMouseAcrossScreens();
    void pinEdgeFollowsMouseAcrossScreens();
    void wheelChangesPinOpacity();
    void opacityIsShownWhileScrolling();
    void annotatingCanBeLeftFromMenu();
    void pinMenuCopiesAndSaves();
    void pinCanBeFlippedAndRotated();
    void doubleClickClosesPin();
    void copiedScreenshotCanBePinnedLater();
    void copiedPinCanBePinnedAgain();
    void copiedScreenshotOutlivesItsScreen();
    void pinCanBeAnnotated_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void pinCanBeAnnotated();
    void pinAnnotationsCanBeEditedAgain();
    void resizedPinCanBeAnnotated();
    void pinCanBeStretched();
    void pinAnnotationsFollowTransforms_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void pinAnnotationsFollowTransforms();
    void brushedMosaicFollowsTransforms();
    void turnedTextCanBeEdited();
    void pinLeavesDesktopUsableWhileAnnotating();
    void pinCanBeAdjustedWhileAnnotating();
    void handlesOutsidePinStayReachable();
    void textCanBeCopied();
    void textAtEdgesCanBeCopied_data();
    void textAtEdgesCanBeCopied();
    void longCaptureTextCanBeCopied();
    void blankTextCopyIsReported();
    void copyAndSave();
    void saveCanBeCanceledOrFail();
    void imageCanBeSavedInEachFormat_data();
    void imageCanBeSavedInEachFormat();
    void savedJpgHasUsualSuffix();
    void defaultImageFormatCanBeChosen();
    void tooLongImageIsSavedInAnotherFormat_data();
    void tooLongImageIsSavedInAnotherFormat();
    void earlierCapturesCanBeShown();
    void earlierAnnotationsCanBeEdited_data() { everyVariantCanBeDrawnAndEdited_data(); }
    void earlierAnnotationsCanBeEdited();
    void currentCaptureIsKeptWhileBrowsing();
    void onlyFinishedCapturesAreKept();
    void earlierCaptureCanBeReselected();
    void earlierLongCaptureCanBeShown();
    void longCaptureContinuesAfterBrowsing();
    void earlierCapturesFollowScreens();
    void numbersAndMaskFollowShownCapture();
    void browsingDiscardsSmartMosaic();
    void oldestCapturesAreForgotten();
    void historyLimitCanBeChanged();
    void lastSelectionCanBeRestored();
    void canceledSelectionIsNotRestored();
    void restoreKeyHasNoOtherUse();
    void restoredSelectionFollowsScreens();
    void browsingKeepsLastSelection();
    void restoredSelectionStartsBlank();
    void longCaptureSelectionCanBeRestored();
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
    void settingsAreGrouped();
    void switchingTabCancelsChange();
    void settingsFitOnScreen();
    void appearanceCanBeChosen();
    void openingAtLoginCanBeChosen();
    void openingAtLoginMayFail();
    void wordingSuitsTheSystem();
    void settingsAreReadable_data();
    void settingsAreReadable();
    void closingSettingsLeavesFront();
    void latestVersionIsReported_data();
    void latestVersionIsReported();
    void newVersionIsOffered();
    void failedCheckIsExplained_data();
    void failedCheckIsExplained();
    void updatesAreCheckedDaily();
    void updatesAreInstalledAutomatically();
    void automaticInstallWaitsUntilUnused();
    void downloadedUpdateCanWaitForUser();
    void automaticUpdatesCanBeTurnedOff();
    void failedAutomaticUpdateIsExplained();
    void updateIsInstalledAutomaticallyOnce();
    void updateCanBeInstalled();
    void failedUpdateIsExplained_data();
    void failedUpdateIsExplained();
    void updateWaitsForCapture();
    void longReleaseNotesCanBeScrolled();

private:
    // 拖动画出来的工具的每种样式，不包括点一下就放在那里的。
    void draggedVariants_data();
    void open(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows = {});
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
    // 选色面板里最近用过的颜色，从左到右。
    static QList<QAbstractButton *> recentColors(const QWidget *picker);
    static QStringList recentColorNames(const QWidget *picker);
    // 打开保存对话框，按 finish 的方式结束它。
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
    // 内容面板里的文字，和从左到右的按钮。
    QString qrText() const { return qrCard()->findChild<QTextEdit *>()->toPlainText(); }
    QStringList qrButtons() const;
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
    // 二级菜单里选数字类型的按钮。
    QToolButton *numberingButton() const { return propertyBar()->findChild<QToolButton *>("numbering"); }
    void typeNextNumber(const QString &number);
    // 从数字类型的菜单里选 text。
    void chooseNumbering(const QString &text);
    // 重新截图，把每个数字放在指定的位置，返回导出的图片。
    QImage numbersPlacedAt(const QList<std::pair<QString, QPoint>> &numbers);
    // 点“OCR 提取文字”，返回识别的结果。截图随之结束。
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
    // 执行 action 前后截图窗口里不同的像素都重绘过。漏掉的像素在屏幕上是残影。
    bool repaintsEverythingChangedBy(const std::function<void()> &action);
    // 二级菜单里调聚光灯遮罩深浅的滑块。
    QSlider *dimmingSlider() const { return propertyBar()->findChildren<QSlider *>().last(); }
    // 收起打开的工具。
    void closeTool();
    // 现在打开的工具，没有打开时为空。
    QString openedTool() const;
    // 按 < 键，回到上一次截图。
    void showEarlier() const { QTest::keyClick(m_overlay, Qt::Key_Comma); }
    // 按 > 键，换成下一次截图，最后是现在的画面。
    // 截几次图，选区的宽度依次是 first 到 last。
    void takeCaptures(int first, int last);
    // 重新开始截图，一直往回翻，返回每次的选区宽度，从新到旧。
    QList<int> rememberedCaptures();
    void showLater() const { QTest::keyClick(m_overlay, Qt::Key_Period); }
    // 按空格键，恢复上次的选区。
    void restoreSelection() const { QTest::keyClick(m_overlay, Qt::Key_Space); }
    // 打开设置窗口。
    void openSettings();
    // 设置窗口里名字是 name 的功能那一行。
    QWidget *shortcutRow(const QString &name) const;
    // 这一行的框里显示的文字。
    QString shownShortcut(const QString &name) const;
    // 这一行下面显示的问题，没有时为空。
    QString shortcutProblem(const QString &name) const;
    // 打开设置窗口，点左边菜单里的 name。
    void openSettingsPage(const QString &name);
    // 打开设置窗口里的“智能打码”。
    void openMosaicSettings() { openSettingsPage("智能打码"); }
    // 打开设置窗口里的 page，选 name。
    void chooseOption(const QString &page, const QString &name);
    void chooseAppearance(const QString &name) { chooseOption("外观", name); }
    // 打开着的页面里现在选中的一项。
    QString chosenOption() const;
    // 打开设置窗口里的“通用”，返回开机时自动启动的勾选框。
    QCheckBox *openLoginOption();
    // 设置窗口里显示着的一个勾选框，没有时为空。
    QCheckBox *settingsOption(const QString &name) const;
    // “智能打码”里的规则，从上到下，空着的也算。
    QList<QLineEdit *> ruleFields() const;
    // 点 parent 里写着 text 的按钮。
    void clickPushButton(const QWidget *parent, const QString &text) const;
    // 点“添加规则”，再输入 rule。
    void addRule(const QString &rule);
    // 点 field 右边的“删除”。
    void deleteRule(const QLineEdit *field) const;
    // field 下面显示的问题，没有时为空。
    QString ruleProblem(const QLineEdit *field) const;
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
    // 点设置窗口里的“全部恢复默认”，在弹出的提示里点 choice。
    void restoreDefaultShortcuts(const QString &choice);
    // 打开设置窗口里的“更新”。
    void openUpdates() { openSettingsPage("更新"); }
    // “更新”里的一个控件，例如 updateControl<QLabel>("status")。没有显示时为空。
    template <typename T> T *updateControl(const QString &name = {}) const;
    QString updateStatus() const { return updateControl<QLabel>("status")->text(); }
    // “更新”里显示不全的文字。
    QStringList clippedUpdateTexts() const;
    // “更新”里显示的问题，没有时为空。
    QString updateProblem() const;
    void clickUpdateOption(const QString &name) const;
    // 打开“更新”，关掉自动下载。
    void turnOffAutomaticUpdates();
    // 关掉自动下载并找到新版本，可以开始更新。
    void offerUpdate();
    // 每小时看一次要不要检查更新。
    void passHour() const { QMetaObject::invokeMethod(m_updater->findChild<QTimer *>("check"), "timeout"); }
    // 过了几分钟，看一次是不是没有在用 Stasis。
    void passIdleTime() const { QMetaObject::invokeMethod(m_updater->findChild<QTimer *>("idle"), "timeout"); }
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
    // 现在显示的提示，没有时为空。
    static QWidget *toolTip();
    // 提示里的文字，依次是名称、快捷键和说明，没有的不算。有文字显示不全时换成说明问题的一句话。
    static QStringList toolTipTexts();
    // 工具栏里的撤销、重做按钮现在能不能点。
    bool canUndo() const { return isButtonEnabled("撤销"); }
    bool canRedo() const { return isButtonEnabled("重做"); }
    bool isButtonEnabled(const QString &text) const;
    // 停一会儿，之后再调样式算新的一步。
    void pauseAdjusting() const { QTest::qWait(600); }
    // 滚动截取时屏幕上的窗口，没有显示时为空。
    CaptureToolbar *scrollToolbar() const;
    QWidget *scrollWindow(const QString &name) const;
    // 按住选区一端的把手拖动 offset。把手跟着鼠标移动。
    void dragHandle(QWidget *handle, const QPoint &offset) const;
    // 停止滚动截取，回到截图窗口，返回导出的长图。
    QImage stoppedLongCapture() const;
    // 框选 selection，进入录屏，再点 options 里的按钮。
    void openRecorder(const QStringList &options = {}, const QRect &selection = kSelection);
    // 同上，并开始录制。
    void startRecording(const QStringList &options = {}, const QRect &selection = kSelection);
    // 点 button 结束录制，等截图界面关闭。
    void finishRecording(const QString &button = "完成");
    // 自动保存的录屏的文件名。
    QStringList savedRecordings() const;
    // 之后弹出的对话框依次用 answers 回答。
    void answerDialogs(QList<std::function<void(QDialog *)>> answers);
    // 录屏现在显示的工具栏，没有时为空。
    CaptureToolbar *recordingBar() const;
    // 录屏范围的边框。
    QWidget *recordingFrame() const;
    // 录屏的边框应该正好围着 area，canAdjust 是上面有没有调整大小的方块。color 是边框的颜色。
    void checkRecordingFrame(const QRect &area, bool canAdjust, QColor *color = nullptr) const;
    // 在屏幕的 pos 按下鼠标时，能调整录屏范围的窗口。为空时点击交给下面的程序。
    QWidget *recordingEdge(const QPoint &pos) const;
    // 从屏幕的 from 按住录屏范围的边，拖到 to。
    void dragRecordingEdge(const QPoint &from, const QPoint &to) const;
    // 录屏工具栏上显示的时间和大小。
    QString recordingStatus() const { return recordingBar()->findChild<QLabel *>("status")->text(); }
    bool isRecordingOptionOn(const QString &text) const;
    // 点 bar 里的 text，关掉随后弹出的对话框。choice 是对话框里要点的按钮，返回对话框的标题。
    QString clickAndAnswer(const QString &text, const QString &choice);
    // 剪贴板里的文件。
    QString copiedFile() const;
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
    // 同上，长截图按钮涂白。看以前的截图时它不能用，颜色变浅。
    QImage shownBesidesLongCapture() const;
    // shown() 加上停在 mouse 的指针。只有画标注时的准星是图片，其他指针由系统画，这里看不到。
    QImage shownWithCursor(const QPoint &mouse) const;

    // 设置和录屏的临时文件都放在这里，测试完一起删除。
    QTemporaryDir m_dataDir;
    // 设置里录屏保存到的文件夹，每个用例开始时是空的。
    const QString m_recordingDir = m_dataDir.filePath("录好的");
    WindowMonitor m_monitor;
    std::unique_ptr<ui::ToolTip> m_toolTip;
    // 以前的截图，每个用例开始时是空的。
    CaptureHistory m_history;
    std::unique_ptr<CaptureSession> m_session;
    // 第一块屏幕的截图窗口。
    CaptureOverlay *m_overlay = nullptr;
    // 正在画标注的窗口：第一块屏幕的截图窗口，或者贴图。
    AnnotationView *m_view = nullptr;
    GlobalShortcuts m_globalShortcuts;
    std::unique_ptr<update::Updater> m_updater;
    std::unique_ptr<settings::SettingsWindow> m_settings;
};

void CaptureTest::initTestCase()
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

void CaptureTest::init()
{
    Shortcuts::shared()->restoreDefaults();
    QSettings().clear();
    QDir(m_recordingDir).removeRecursively();
    QDir().mkpath(m_recordingDir);
    QSettings().setValue("recording/directory", m_recordingDir);
    ui::applySavedColorScheme();
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
    previousAppRestored = false;
    takenHotkeys.clear();
    FakeRecording::error.clear();
    microphoneAllowed = false;
    microphoneWillBeAllowed = false;
    keyPressesAllowed = false;
    accessSettingsOpened = false;
    writtenAvif = {};
    loginItemState = platform::LoginItem::Off;
    loginItemDenied = false;
    loginItemError.clear();
    FakeInstaller::obstacle.clear();
    FakeInstaller::error.clear();
    QCoreApplication::setApplicationVersion("0.1.0");
    m_updater = std::make_unique<update::Updater>();
    m_history = {};
    openWithSelection();
}

void CaptureTest::cleanup()
{
    m_session.reset();
    m_settings.reset();
    qDeleteAll(pins());
    const QStringList unprepared = std::exchange(m_monitor.unprepared, {});
    QVERIFY2(unprepared.isEmpty(),
             qPrintable("显示之前没有用 platform::prepare…Window() 设置层级：" + unprepared.join(", ")));
}

void CaptureTest::open(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows)
{
    m_session = std::make_unique<CaptureSession>(frames, windows, m_history);
    m_session->start();
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *overlay = qobject_cast<CaptureOverlay *>(window);
            overlay && overlay->geometry() == frames.first().geometry)
            m_overlay = overlay;
    }
    m_view = m_overlay;
    QVERIFY(QTest::qWaitForWindowExposed(m_overlay));
}

void CaptureTest::openWithSelection(const platform::ScreenFrame &frame)
{
    open({frame});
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
            m_view->activateWindow();
            return button->defaultAction()->text() == spec.name && button->isChecked();
        }
    }
    return false;
}

void CaptureTest::openShape(Tool tool, int variant, int width)
{
    QVERIFY(openTool(toolSpec(tool)));
    // 粗细只能在空心时调，切换到实心后保留。
    variantButtons()[kOutlined]->click();
    propertyBar()->findChild<QSlider *>()->setValue(width);
    variantButtons()[variant]->click();
}

void CaptureTest::draw(const ToolSpec &spec, const QPoint &from, const QPoint &to)
{
    drag(m_view, m_view->mapFromGlobal(from), m_view->mapFromGlobal(to));
    if (spec.tool != Tool::Text)
        return;
    typeText("文字标注文字标注文字标注");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
}

QTextEdit *CaptureTest::textEditor() const
{
    auto *editor = m_view->findChild<QTextEdit *>();
    return editor && editor->isVisible() ? editor : nullptr;
}

void CaptureTest::typeText(const QString &text)
{
    QInputMethodEvent event;
    event.setCommitString(text);
    QApplication::sendEvent(QApplication::focusWidget(), &event);
}

void CaptureTest::clickAndType(const QPoint &pos, const QString &text)
{
    QVERIFY(openTool(toolSpec(Tool::Text)));
    clickView(pos);
    QVERIFY(textEditor());
    QVERIFY(textEditor()->hasFocus());
    typeText(text);
}

void CaptureTest::closeTool()
{
    for (QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->isChecked())
            QTest::mouseClick(button, Qt::LeftButton, {}, {10, 10});
    }
    QVERIFY(!propertyBar()->isVisible());
}

QImage CaptureTest::drawnOnce(const QRect &rect)
{
    drag(m_overlay, rect.topLeft(), rect.topLeft() + QPoint(rect.width(), rect.height()));
    const QImage image = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    return image;
}

bool CaptureTest::repaintsEverythingChangedBy(const std::function<void()> &action)
{
    const QImage before = m_view->grab().toImage();
    QCoreApplication::processEvents();
    m_monitor.painted = {};
    action();
    if (!QTest::qWaitFor([this] { return !m_monitor.painted.isEmpty(); }))
        return false;
    QCoreApplication::processEvents();
    const QRegion painted = m_monitor.painted;
    const QImage after = m_view->grab().toImage();
    return std::ranges::all_of(changedPixels(before, after),
                               [&](const QPoint &pixel) { return painted.contains(pixel); });
}

QImage CaptureTest::shown() const
{
    QImage image(kScreenSize * kScale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(kScale);
    m_view->render(&image, m_view->pos());
    return image;
}

QImage CaptureTest::shownBesidesLongCapture() const
{
    QImage image = shown();
    for (const QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->isVisible() && button->defaultAction()->text() == "长截图")
            QPainter(&image).fillRect(QRect(button->mapTo(m_view, QPoint()), button->size()), Qt::white);
    }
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
    QCOMPARE(qRound(image.dotsPerMeterX() * 0.0254), kImageDpi);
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

void CaptureTest::rightClickGoesBack()
{
    constexpr QRect window(300, 200, 300, 200);
    const platform::ScreenFrame frame = gradientFrame();
    const auto openPicking = [&] {
        open({frame, plainFrame({kScreenSize.width(), 0})}, {{window, 0}});
        hover(m_overlay, {400, 300});
    };
    const auto isPicking = [this] {
        return m_overlay->isVisible() && !m_overlay->hasSelection() && !toolbar()->isVisible()
            && !propertyBar()->isVisible() && magnifier(m_overlay);
    };
    const auto rightClick = [](QWidget *widget, const QPoint &pos) {
        QTest::mouseClick(widget, Qt::RightButton, {}, pos);
    };

    // 点选了识别出的窗口，右键回到识别，马上又能看到鼠标下面的窗口；再按一次退出截图。
    openPicking();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    skipMotion();
    const QImage picking = shown();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), window);
    rightClick(m_overlay, {400, 300});
    QVERIFY(isPicking());
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    skipMotion();
    QCOMPARE(difference(shown(), picking), "");
    QCOMPARE(finished.count(), 0);
    rightClick(m_overlay, {400, 300});
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible());

    // 手动框选的区域也一样，在选区外面或者另一块屏幕上按也可以，打开的工具一起收起。
    for (const bool onOther : {false, true}) {
        openPicking();
        drag(m_overlay, {100, 80}, {600, 380});
        QVERIFY(openTool(toolSpec(Tool::Rectangle)));
        rightClick(onOther ? secondOverlay() : m_overlay, {20, 20});
        if (onOther)
            hover(m_overlay, {20, 20});
        QVERIFY(isPicking());
        drag(m_overlay, {100, 80}, {600, 380});
        QVERIFY(!propertyBar()->isVisible());
    }

    // 工具栏和二级菜单上的右键没有操作。
    QVERIFY(openTool(toolSpecs().first()));
    const QImage before = exported();
    for (QWidget *panel : QList<QWidget *>{toolbar(), propertyBar(), toolbar()->findChild<QToolButton *>()})
        rightClick(panel, {3, 3});
    QCOMPARE(exported(), before);
    QVERIFY(m_overlay->hasSelection() && propertyBar()->isVisible());

    // 按着左键框选到一半时按右键，放弃这个选区，再松开左键也不会留下什么。
    openPicking();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {100, 80});
    QTest::mouseMove(m_overlay, {250, 180});
    QVERIFY(m_overlay->hasSelection());
    rightClick(m_overlay, {250, 180});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {250, 180});
    QVERIFY(isPicking());
}

// 标注可能画了很久，不小心按到右键不能丢。
void CaptureTest::rightClickKeepsAnnotations()
{
    open({gradientFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const auto rightClickEverywhere = [this] {
        for (const QPoint &pos : {QPoint(250, 200), kSelection.center(), QPoint(20, 20)})
            QTest::mouseClick(m_overlay, Qt::RightButton, {}, pos);
        QTest::mouseClick(secondOverlay(), Qt::RightButton, {}, {20, 20});
    };
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    rightClickEverywhere();
    QCOMPARE(m_overlay->selection(), kSelection);
    QVERIFY(propertyBar()->isVisible());
    QCOMPARE(difference(exported(), drawn), "");

    // 画到一半时按了右键，接着画，结果和没有按过一样。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150});
    QTest::mouseMove(m_overlay, {240, 200});
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {240, 200});
    QTest::mouseMove(m_overlay, {300, 250});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 250});
    QCOMPARE(difference(exported(), drawn), "");

    // 正在写的文字也一样，之后接着写。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    clickAndType({400, 200}, "文");
    rightClickEverywhere();
    QVERIFY(textEditor());
    typeText("字");
    QCOMPARE(textEditor()->toPlainText(), "文字");

    // 标注都删掉以后，又可以用右键后退。
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {250, 200});
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(finished.count(), 0);
}

// 收起工具后在选区外按左键本来是重新框选，有标注时不能因此丢掉它们。
void CaptureTest::reselectingKeepsAnnotations()
{
    open({gradientFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    closeTool();
    const QImage drawn = exported();
    // 在另一块屏幕上点一下也没有作用，指针不提示可以框选。
    hover(secondOverlay(), {20, 20});
    QCOMPARE(secondOverlay()->cursor().shape(), Qt::ArrowCursor);
    QTest::mouseClick(secondOverlay(), Qt::LeftButton, {}, {20, 20});
    for (CaptureOverlay *overlay : {m_overlay, secondOverlay()}) {
        drag(overlay, {20, 20}, {60, 50});
        QCOMPARE(m_overlay->selection(), kSelection);
        QVERIFY(!secondOverlay()->hasSelection());
        QCOMPARE(difference(exported(), drawn), "");
    }
    // 选区仍然可以移动和调整。
    drag(m_overlay, {550, 330}, {560, 330});
    QCOMPARE(m_overlay->selection(), kSelection.translated(10, 0));
    drag(m_overlay, {110, 80}, {100, 80});
    QCOMPARE(m_overlay->selection(), kSelection.adjusted(0, 0, 10, 0));

    // 标注删掉以后又可以重新框选。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {250, 200});
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    hover(m_overlay, {20, 20});
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    drag(m_overlay, {20, 20}, {60, 50});
    QCOMPARE(m_overlay->selection(), QRect(20, 20, 40, 30));
    drag(secondOverlay(), {30, 30}, {90, 80});
    QCOMPARE(secondOverlay()->selection(), QRect(30, 30, 60, 50));
    QVERIFY(!m_overlay->hasSelection());
}

void CaptureTest::outsideClickExtendsSelection_data()
{
    QTest::addColumn<QPoint>("pos");
    QTest::addColumn<QRect>("extended");
    // 点到的像素也在选区里。只有一个方向在外面时，另一个方向不变。
    QTest::newRow("右") << QPoint(700, 200) << QRect(QPoint(100, 80), QPoint(700, 379));
    QTest::newRow("左") << QPoint(30, 200) << QRect(QPoint(30, 80), QPoint(599, 379));
    QTest::newRow("上") << QPoint(300, 20) << QRect(QPoint(100, 20), QPoint(599, 379));
    QTest::newRow("下") << QPoint(300, 500) << QRect(QPoint(100, 80), QPoint(599, 500));
    QTest::newRow("右下") << QPoint(700, 500) << QRect(QPoint(100, 80), QPoint(700, 500));
    QTest::newRow("左上") << QPoint(30, 20) << QRect(QPoint(30, 20), QPoint(599, 379));
    QTest::newRow("屏幕右边缘") << QPoint(799, 200) << QRect(QPoint(100, 80), QPoint(799, 379));
    // QTest 把 (0, 0) 当成没有指定位置。
    QTest::newRow("屏幕左边缘") << QPoint(0, 1) << QRect(QPoint(0, 1), QPoint(599, 379));
}

void CaptureTest::outsideClickExtendsSelection()
{
    QFETCH(QPoint, pos);
    QFETCH(QRect, extended);
    const platform::ScreenFrame frame = gradientFrame();
    const auto original = [&](const QRect &rect) {
        return frame.image.copy(QRect(rect.topLeft() * kScale, rect.size() * kScale));
    };
    openWithSelection(frame);
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mouseClick(m_overlay, Qt::LeftButton, {}, pos); }));
    QCOMPARE(m_overlay->selection(), extended);
    QCOMPARE(difference(exported(), original(extended)), "");

    // 有标注时也可以延长，标注留在原来的内容上。
    openWithSelection(frame);
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    closeTool();
    const QImage drawn = exported();
    hover(m_overlay, pos);
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, pos);
    QCOMPARE(m_overlay->selection(), extended);
    const QPoint offset = kSelection.topLeft() - extended.topLeft();
    QCOMPARE(difference(exported().copy(QRect(offset * kScale, drawn.size())), drawn), "");
}

// 在选区外按下以后，松开才知道是点击还是拖动。
void CaptureTest::outsideClickIsNotADrag()
{
    openWithSelection();
    // 按下时选区不变，手抖了几个像素仍然是点击。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {700, 200});
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::mouseMove(m_overlay, {702, 201});
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {702, 201});
    const QRect extended(QPoint(100, 80), QPoint(702, 379));
    QCOMPARE(m_overlay->selection(), extended);

    // 拖动是从按下的地方重新框选。用按键只移动了 1 像素也是拖动。
    drag(m_overlay, {20, 420}, {90, 500});
    QCOMPARE(m_overlay->selection(), QRect(20, 420, 70, 80));
    pressMouse(m_overlay, {300, 100});
    tapKey(m_overlay, Qt::Key_D, 2);
    tapKey(m_overlay, Qt::Key_S);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(300, 100, 2, 1));

    // 按着左键时用右键放弃了选区，松开左键不会再选中什么。
    openWithSelection();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {700, 200});
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {700, 200});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {700, 200});
    QVERIFY(!m_overlay->hasSelection());

    // 选了工具时，在选区外点击仍然属于工具。
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {700, 200});
    QCOMPARE(m_overlay->selection(), kSelection);
}

void CaptureTest::rightClickLeavesLongCapture()
{
    ScrollingPage page({5000, 5000});
    startLongCapture(page);
    const QImage frozen = page.screen().copy(QRect(kSelection.topLeft() * kScale, kSelection.size() * kScale));
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 600));

    // 还没有滚动过，没有东西会丢。回到识别时，显示的是原来定格的画面，长图和缩略图都收起。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, kSelection.center());
    QVERIFY(!m_overlay->hasSelection());
    QVERIFY(!m_overlay->findChild<QWidget *>("scrollPreview")->isVisible());
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QCOMPARE(difference(exported(), frozen), "");
    // 选区又可以调整了。
    drag(m_overlay, kSelection.center(), kSelection.center() + QPoint(50, 0));
    QCOMPARE(m_overlay->selection(), kSelection.translated(50, 0));

    // 可以重新开始长截图，只有新的内容，滚动方向沿用刚才选的。
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    page.sendFrame();
    page.scrollTo({200, 0});
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), QSize(1200, 600));
    QCOMPARE(difference(image, page.content(page.visible(kSelection.translated(50, 0), {}).adjusted(0, 0, 200, 0))),
             "");
}

void CaptureTest::rightClickLeavesScrolling_data()
{
    QTest::addColumn<bool>("stopped");
    QTest::newRow("正在滚动") << false;
    QTest::newRow("停下来以后") << true;
}

void CaptureTest::rightClickLeavesScrolling()
{
    QFETCH(bool, stopped);
    constexpr QRect window(300, 200, 300, 200);
    ScrollingPage page;
    open({{QRect({}, kScreenSize), page.screen()}, plainFrame({kScreenSize.width(), 0})}, {{window, 0}});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QCursor::setPos(400, 300);
    QCoreApplication::processEvents();
    hover(m_overlay, {400, 300});
    skipMotion();
    const QImage picking = shown();
    drag(m_overlay, {100, 80}, {600, 380});
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    QVERIFY(!secondOverlay()->isVisible());
    page.sendFrame();
    outsideMenusClosed = false;
    // 滚动时点击落在下面的程序上。在别的屏幕上点右键和截图无关。
    FakeOutsideClicks::press(Qt::RightButton, {kScreenSize.width() + 10, 200});
    QVERIFY(scrollToolbar() && FakeOutsideClicks::reachedPage);
    if (stopped) {
        clickButton(scrollToolbar(), "长截图");
        QTest::mouseClick(m_overlay, Qt::RightButton, {}, {400, 300});
    } else {
        FakeOutsideClicks::press(Qt::RightButton, {400, 300});
        QVERIFY(!FakeOutsideClicks::reachedPage);
        // 截图窗口出现时右键还按着，松开不能再算一次后退。
        QTest::mouseRelease(m_overlay, Qt::RightButton, {}, {400, 300});
    }

    // 回到识别窗口的阶段，每块屏幕都能识别，截图界面重新接收键盘输入。
    QCOMPARE(finished.count(), 0);
    // 下面的程序弹出的菜单要关掉。
    QCOMPARE(outsideMenusClosed, !stopped);
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeOutsideClicks::current);
    QVERIFY(!FakeStream::current);
    QVERIFY(m_overlay->isVisible() && !m_overlay->hasSelection() && !toolbar()->isVisible());
    QVERIFY(secondOverlay()->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(m_overlay));
    skipMotion();
    QCOMPARE(difference(shown(), picking), "");

    // 可以重新框选，长截图的按钮没有停在按下的样子，再开始时是新的一张。
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    page.sendFrame();
    QCOMPARE(stoppedLongCapture().size(), kSelection.size() * kScale);
    // 很快地连按两下，先退回，再退出。Qt 把第二次按下报告为双击。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {400, 300});
    QCOMPARE(finished.count(), 0);
    QTest::mouseDClick(m_overlay, Qt::RightButton, {}, {400, 300});
    QTest::mouseRelease(m_overlay, Qt::RightButton, {}, {400, 300});
    QCOMPARE(finished.count(), 1);
}

// 长图可能滚了很久，按右键只停下来，不丢掉它。
void CaptureTest::rightClickKeepsLongImage()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 300});
    const QImage expected = page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 300));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const auto rightClickPage = [this] {
        appActivated = false;
        outsideMenusClosed = false;
        FakeOutsideClicks::press(Qt::RightButton, {300, 200});
        QTest::mouseRelease(m_overlay, Qt::RightButton, {}, {300, 200});
        // 点的是下面的程序，要重新成为前台程序，关掉它弹出的菜单。
        QVERIFY(appActivated && outsideMenusClosed);
        QVERIFY(!scrollToolbar());
        QVERIFY(QTest::qWaitForWindowActive(m_overlay));
        QCOMPARE(m_overlay->selection(), kSelection);
    };
    rightClickPage();
    QCOMPARE(difference(exported(), expected), "");
    // 停下来以后按右键没有作用。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 200});
    QCOMPARE(difference(exported(), expected), "");
    // 可以接着滚动。
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    page.scrollTo({0, 500});
    rightClickPage();
    QCOMPARE(exported().size(), expected.size() + QSize(0, 200));

    // 画好标注以后才开始长截图，还没有滚动时也只是停下来，标注还在。
    ScrollingPage other;
    open({{QRect({}, kScreenSize), other.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    other.sendFrame();
    rightClickPage();
    QCOMPARE(difference(exported(), drawn), "");
    QCOMPARE(finished.count(), 0);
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

void CaptureTest::draggedVariants_data()
{
    QTest::addColumn<int>("tool");
    QTest::addColumn<int>("variant");
    for (int tool = 0; tool < toolSpecs().size(); ++tool) {
        if (isPlacedByClick(toolSpecs()[tool].tool))
            continue;
        for (int variant = 0; variant < toolSpecs()[tool].variants.size(); ++variant)
            QTest::addRow("%s-%d", qPrintable(toolSpecs()[tool].settingsKey), variant) << tool << variant;
    }
}

// 每种工具的每种样式都要满足的要求。新工具加进 toolSpecs() 后自动检查。
void CaptureTest::everyVariantCanBeDrawnAndEdited()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    if (toolSpecs()[tool].tool == Tool::Mosaic)
        openWithSelection(gradientFrame());
    const ToolSpec &spec = toolSpecs()[tool];
    const QImage blank = exported();
    QVERIFY2(openTool(spec), "工具栏里打不开这个工具");
    QCOMPARE(variantButtons().size(), spec.variants.size());
    // 只有一种样式时没有可选的，不显示按钮。
    QCOMPARE(variantButtons()[variant]->isVisible(), spec.variants.size() > 1);
    variantButtons()[variant]->click();
    propertyBar()->findChild<QSlider *>()->setValue(annotation::kMaxWidth);

    // 用最粗的线条，接近水平，漏算粗细或起伏时超出得最明显。
    QVERIFY2(repaintsEverythingChangedBy([&] { draw(spec, {200, 200}, {420, 210}); }),
             "bounds() 没有包住画出来的全部内容");

    // 颜色换算到显示器的色彩空间后，看起来和设定值一样。
    const QImage drawn = exported();
    const QList<QPoint> pixels = changedPixels(blank, drawn);
    QVERIFY(!pixels.isEmpty());
    if (spec.hasColor || (spec.tool == Tool::Mosaic && variant == 1)) {
        const QColor color = mainColor(drawn, pixels);
        QVERIFY2(sameColor(color, spec.defaultStyle.color), qPrintable("导出的颜色是 " + color.name()));
    }

    // 换成别的工具会取消选中，导出的图片不变：选中时显示的骨架不会被导出。
    const ToolSpec &other = toolSpecs()[tool == 0 ? 1 : 0];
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
    if (spec.variants[variant].hasWidth)
        QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), annotation::kMaxWidth);

    // 马赛克的纹理固定在画布上，平移区域后应该和直接在新位置绘制一样。
    if (spec.tool == Tool::Mosaic) {
        const QImage moved = exported();
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
        QCOMPARE(exported(), blank);
        QCOMPARE(moved, drawnOnce(QRect(200, 200, 220, 10).translated(offset)));
        return;
    }
    // 拖动后整体平移，形状不变。
    const QRect visible(QPoint(), drawn.size() - QSize(offset.x(), offset.y()) * kScale);
    QCOMPARE(exported().copy(visible.translated(offset * kScale)), drawn.copy(visible));

    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
}

bool CaptureTest::isButtonEnabled(const QString &text) const
{
    const QList<QToolButton *> buttons = toolbar()->findChildren<QToolButton *>();
    return std::ranges::any_of(buttons, [&](const QToolButton *button) {
        return button->defaultAction()->text() == text && button->isEnabled();
    });
}

// 每种工具的画、移动、改样式和删除都能逐步撤销，再逐步重做。新工具加进 toolSpecs() 后自动检查。
void CaptureTest::everyVariantCanBeUndone()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    if (spec.tool == Tool::Mosaic)
        openWithSelection(gradientFrame());
    // 默认的描边是白色，在白色画面上看不出来。
    if (spec.tool == Tool::Text)
        openWithSelection(grayFrame());
    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    QVERIFY(!canUndo());
    QVERIFY(!canRedo());

    QList<QImage> steps{exported()};
    const auto finishStep = [&] {
        steps.append(exported());
        QVERIFY(steps.last() != steps[steps.size() - 2]);
    };
    draw(spec, {200, 200}, {420, 260});
    finishStep();
    // 图形拖右下角的手柄，线条拖终点。文字的框会随内容变高，拖右上角。
    const QPoint corner(420, spec.tool == Tool::Text ? 200 : 260);
    drag(m_overlay, corner, corner - QPoint(120, 0));
    finishStep();
    if (spec.variants.size() > 1) {
        variantButtons()[(variant + 1) % spec.variants.size()]->click();
        finishStep();
    }
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    finishStep();
    QCOMPARE(difference(steps.last(), steps.first()), "");

    // 一半用按钮，一半用快捷键。
    for (qsizetype i = steps.size() - 2; i >= 0; --i) {
        QVERIFY(canUndo());
        QVERIFY(repaintsEverythingChangedBy([&] {
            if (i % 2)
                clickButton(toolbar(), "撤销");
            else
                QTest::keySequence(m_overlay, QKeySequence::Undo);
        }));
        QCOMPARE(difference(exported(), steps[i]), "");
    }
    QVERIFY(!canUndo());
    for (qsizetype i = 1; i < steps.size(); ++i) {
        QVERIFY(canRedo());
        QVERIFY(repaintsEverythingChangedBy([&] {
            if (i % 2)
                clickButton(toolbar(), "重做");
            else
                QTest::keySequence(m_overlay, QKeySequence::Redo);
        }));
        QCOMPARE(difference(exported(), steps[i]), "");
    }
    QVERIFY(!canRedo());

    // 撤销回来的标注仍然可以选中和修改，不影响更早的步骤。
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QVERIFY(m_overlay->hasWork());
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    const QImage restored = exported();
    const QPoint middle(300, 230);
    const QList<QPoint> pixels = changedPixels(steps.first(), restored);
    const auto toMiddle = [&](const QPoint &pixel) {
        return (kSelection.topLeft() + pixel / kScale - middle).manhattanLength();
    };
    // 聚光灯四周都变暗了，它的上边在 y = 200。
    const QPoint grab = spec.tool == Tool::Spotlight
        ? QPoint(250, 200)
        : kSelection.topLeft() + *std::ranges::min_element(pixels, {}, toMiddle) / kScale;
    drag(m_overlay, grab, grab + QPoint(20, 30));
    QVERIFY(exported() != restored);
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), restored), "");
}

// 一次拖动、一次连续的调整算一步，没有改变标注的操作不算。
void CaptureTest::undoFollowsUserSteps()
{
    const auto undo = [this] { QTest::keySequence(m_overlay, QKeySequence::Undo); };
    const QImage blank = exported();
    openShape(Tool::Rectangle, kOutlined);
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage drawn = exported();
    auto *slider = propertyBar()->findChild<QSlider *>();
    const int y = slider->height() / 2;

    // 拖滑杆时中途停下来想一想，松开之前都是一步。
    QTest::mousePress(slider, Qt::LeftButton, {}, {slider->width() / 4, y});
    for (const int x : {slider->width() / 3, slider->width() / 2, slider->width() * 3 / 4}) {
        QTest::mouseMove(slider, {x, y});
        pauseAdjusting();
    }
    QTest::mouseRelease(slider, Qt::LeftButton, {}, {slider->width() * 3 / 4, y});
    const QImage thick = exported();
    QVERIFY(thick != drawn);
    pauseAdjusting();
    // 连续滚动滚轮也是一步。
    for (int i = 0; i < 5; ++i)
        QTest::wheelEvent(m_overlay->windowHandle(), {150, 100}, {0, -QWheelEvent::DefaultDeltasPerStep});
    QVERIFY(exported() != thick);
    undo();
    QCOMPARE(difference(exported(), thick), "");
    undo();
    QCOMPARE(difference(exported(), drawn), "");
    undo();
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());

    // 点一下选中、点空白处取消选中、没有画出内容的点击，以及调了又调回去，都不算一步。
    drag(m_overlay, {200, 150}, {400, 250});
    const int width = slider->value();
    slider->setValue(width + 3);
    slider->setValue(width);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {450, 300});
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {450, 300});
    // 没有选中的标注时，改的只是之后画的样式。
    slider->setValue(width + 5);
    undo();
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());

    // 正在拖动时不撤销，松开以后才可以。
    slider->setValue(width);
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage before = exported();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::mouseMove(m_overlay, {320, 170});
    const QImage moving = exported();
    undo();
    QCOMPARE(difference(exported(), moving), "");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {320, 170});
    undo();
    QCOMPARE(difference(exported(), before), "");
    // 重做也一样。只是按住、没有拖动，不影响之后重做。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), before), "");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), moving), "");
}

// 撤销以后又画了新的，撤销掉的就不能再重做。
void CaptureTest::newStepDiscardsRedo()
{
    openShape(Tool::Rectangle, kFilled);
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {260, 200});
    const QImage first = exported();
    drag(m_overlay, {300, 150}, {360, 200});
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    // 撤销以后没有选中的标注，按 delete 不会误删。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(difference(exported(), first), "");
    QVERIFY(canRedo());
    drag(m_overlay, {400, 150}, {460, 200});
    const QImage other = exported();
    QVERIFY(!canRedo());
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), other), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
}

// 画笔从按下到松开是一步，撤销只去掉这一笔。
void CaptureTest::brushStrokesAreUndoneOneByOne()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    const QImage blank = exported();
    drag(m_overlay, {180, 130}, {300, 260});
    const QImage rectangle = exported();
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    QCOMPARE(difference(exported(), rectangle), "");
    drag(m_overlay, {200, 200}, {440, 200});
    const QImage first = exported();
    variantButtons()[0]->click();
    drag(m_overlay, {350, 120}, {350, 300});
    const QImage both = exported();
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), rectangle), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    for (int i = 0; i < 3; ++i)
        clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), both), "");
}

void CaptureTest::maskDepthCanBeUndone()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    drag(m_overlay, {200, 150}, {400, 250});
    const int depth = dimmingSlider()->value();
    const QImage lit = exported();
    for (const int value : {60, 70, 80})
        dimmingSlider()->setValue(value);
    const QImage dark = exported();
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), lit), "");
    QCOMPARE(dimmingSlider()->value(), depth);
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), dark), "");
    QCOMPARE(dimmingSlider()->value(), 80);
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    // 没有聚光灯时，深浅只是之后画的设置，调它不算一步。
    dimmingSlider()->setValue(50);
    QVERIFY(!canUndo());
    QVERIFY(canRedo());
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), lit), "");
}

// 正在输入时先撤销输入的内容，都撤销完了再撤销更早的步骤。
void CaptureTest::typingCanBeUndone()
{
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {400, 150}, {460, 200});
    const QImage rectangle = exported();

    clickAndType({200, 200}, "文字");
    const QImage typed = exported();
    clickButton(toolbar(), "撤销");
    QVERIFY(textEditor());
    QCOMPARE(textEditor()->toPlainText(), "");
    clickButton(toolbar(), "重做");
    QCOMPARE(textEditor()->toPlainText(), "文字");
    QCOMPARE(difference(exported(), typed), "");
    // 按键和按钮一样。空的框撤销后只是收起来，之前画的还在。
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QCOMPARE(textEditor()->toPlainText(), "");
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QVERIFY(!textEditor());
    QCOMPARE(difference(exported(), rectangle), "");
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(changedPixels(exported(), rectangle).size(), 60 * 50 * kScale * kScale);
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), rectangle), "");

    // 输入到一半改了颜色，按做的先后撤销：先是颜色，再是文字。
    clickAndType({200, 200}, "文字");
    QTest::mouseClick(colorButtons()[3], Qt::LeftButton);
    const QImage blue = exported();
    QVERIFY(blue != typed);
    typeText("更多");
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QCOMPARE(textEditor()->toPlainText(), "文字");
    QCOMPARE(difference(exported(), blue), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), typed), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), rectangle), "");
    clickButton(toolbar(), "重做");
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), blue), "");
}

// 重新编辑一段文字，从进入编辑到结束是一步。编辑时拖动框单独算一步。
void CaptureTest::editedTextCanBeUndone()
{
    const QImage blank = exported();
    clickAndType({200, 200}, "第一次");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage first = exported();
    const auto edit = [this] {
        clickView({215, 200});
        if (!textEditor())
            clickView({215, 200});
        QVERIFY(textEditor());
    };
    edit();
    QCOMPARE(textEditor()->toPlainText(), "第一次");
    typeText("第二次");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage second = exported();
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), second), "");

    // 再次进入编辑，还没有输入时撤销的是上一步。上次输入的内容不会一个个退回来。
    edit();
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QVERIFY(!textEditor());
    QCOMPARE(difference(exported(), first), "");
    edit();
    QTest::keySequence(textEditor(), QKeySequence::Redo);
    QVERIFY(!textEditor());
    QCOMPARE(difference(exported(), second), "");
    clickButton(toolbar(), "撤销");

    // 输入以后按住框的边拖动，先撤销移动，再撤销输入。
    edit();
    typeText("移动");
    const QImage typed = exported();
    const QPoint edge = textEditor()->geometry().topLeft() + QPoint(20, -6);
    drag(m_overlay, edge, edge + QPoint(60, 50));
    QVERIFY(textEditor());
    QVERIFY(exported() != typed);
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), typed), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");

    // 删光内容就是删掉这段文字，也能撤销。
    edit();
    QTest::keySequence(textEditor(), QKeySequence::SelectAll);
    QTest::keyClick(textEditor(), Qt::Key_Backspace);
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QCOMPARE(difference(exported(), blank), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());
}

// 放弃选区以后重新框选，之前的步骤不会带过来。
void CaptureTest::undoIsClearedWithSelection()
{
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    clickButton(toolbar(), "撤销");
    QVERIFY(canRedo());
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {250, 200});
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, kSelection.topLeft(), kSelection.bottomRight());
    QVERIFY(toolbar()->isVisible());
    QVERIFY(!canUndo());
    QVERIFY(!canRedo());
    const QImage blank = exported();
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), blank), "");
}

// 长截图换了画面的起点，之前每一步的标注都留在原来的内容上。
void CaptureTest::longCaptureCanBeUndone()
{
    ScrollingPage page({1360, 5000});
    page.scroll = {0, 400};
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    drag(m_overlay, {250, 150}, {290, 170});
    const QImage moved = exported();
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    // 向上滚动，长图的起点跟着变。
    page.scrollTo({0, 100});
    const QRect original(0, 300, 1000, 600);
    QCOMPARE(difference(stoppedLongCapture().copy(original), moved), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported().copy(original), drawn), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported().copy(original), blank), "");
    clickButton(toolbar(), "重做");
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported().copy(original), moved), "");
}

// 翻转、旋转整张贴图不算标注的步骤，之前每一步的标注都跟着变。
void CaptureTest::pinAnnotationsCanBeUndone()
{
    PinnedImage *pin = pinSelection(plainFrame());
    annotatePin(pin);
    QVERIFY(!canUndo());
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), {200, 150}, {300, 250});
    const QImage drawn = copiedPin(pin);
    drag(m_view, m_view->mapFromGlobal(QPoint(250, 200)), m_view->mapFromGlobal(QPoint(350, 220)));
    const QImage moved = copiedPin(pin);
    clickButton(toolbar(), "完成标注");
    choosePinMenu(pin, "水平翻转");
    choosePinMenu(pin, "向右旋转 90°");
    const auto turned = [](const QImage &image) {
        return image.flipped(Qt::Horizontal).transformed(QTransform().rotate(90));
    };
    annotatePin(pin);
    QVERIFY(looksSame(copiedPin(pin), turned(moved)));
    QTest::keySequence(m_view, QKeySequence::Undo);
    QVERIFY(looksSame(copiedPin(pin), turned(drawn)));
    QTest::keySequence(m_view, QKeySequence::Redo);
    QVERIFY(looksSame(copiedPin(pin), turned(moved)));
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(mainColor(copiedPin(pin), {QPoint(300, 300)}), QColor(Qt::white));
    QVERIFY(!canUndo());
}

void CaptureTest::selectedAnnotationCanBeChanged()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    if (toolSpecs()[tool].tool == Tool::Mosaic)
        openWithSelection(gradientFrame());
    const ToolSpec &spec = toolSpecs()[tool];
    QVERIFY(openTool(spec));
    auto *slider = propertyBar()->findChild<QSlider *>();
    variantButtons()[variant]->click();
    slider->setValue(9);
    drag(m_overlay, {200, 150}, {420, 260});
    const QImage expected = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 先画成别的样子，再改成 expected：拖两个端点或对角，改粗细和样式。
    variantButtons()[(variant + 1) % spec.variants.size()]->click();
    slider->setValue(3);
    drag(m_overlay, {150, 180}, {300, 200});
    QVERIFY(exported() != expected);
    QTest::mouseMove(m_overlay, {300, 200});
    QCOMPARE(m_overlay->cursor().shape(), isShape(spec.tool) ? Qt::SizeFDiagCursor : Qt::PointingHandCursor);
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

void CaptureTest::shiftLocksDirection_data()
{
    QTest::addColumn<int>("tool");
    QTest::addColumn<int>("variant");
    for (int tool = 0; tool < toolSpecs().size(); ++tool) {
        if (isShape(toolSpecs()[tool].tool) || isPlacedByClick(toolSpecs()[tool].tool))
            continue;
        for (int variant = 0; variant < toolSpecs()[tool].variants.size(); ++variant)
            QTest::addRow("%s-%d", qPrintable(toolSpecs()[tool].settingsKey), variant) << tool << variant;
    }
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
    if (toolSpecs()[tool].tool == Tool::Mosaic)
        openWithSelection(gradientFrame());
    const QPoint start(200, 200);
    const QPoint pos(400, 230);
    QVERIFY(openTool(toolSpecs()[tool]));
    variantButtons()[variant]->click();
    drag(m_overlay, start, pos);
    const QImage free = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    // 一直按住 Shift 画出来的样子。
    drag(m_overlay, start, pos, Qt::ShiftModifier);
    const QImage constrained = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QVERIFY(constrained != free);

    // 鼠标停着不动，按下和松开 Shift 立刻生效。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, start);
    QTest::mouseMove(m_overlay, pos);
    QTest::keyPress(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), constrained);
    QTest::keyRelease(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), free);
    QTest::keyPress(m_overlay, Qt::Key_Shift);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, Qt::ShiftModifier, pos);
    // 松开鼠标后画完了，再松开 Shift 不影响它。
    QTest::keyRelease(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), constrained);
    QTest::keyClick(m_overlay, Qt::Key_Shift);
    QCOMPARE(exported(), constrained);
}

void CaptureTest::clickDrawsNothing()
{
    const QImage blank = exported();
    for (const ToolSpec &spec : toolSpecs()) {
        if (spec.tool == Tool::Number)
            continue;
        QVERIFY(openTool(spec));
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, kSelection.center());
        m_overlay->grab();
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, kSelection.center());
        QCOMPARE(exported(), blank);
    }
}

void CaptureTest::shapeFillsDraggedArea_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<int>("variant");
    QTest::newRow("空心矩形") << Tool::Rectangle << kOutlined;
    QTest::newRow("实心矩形") << Tool::Rectangle << kFilled;
    QTest::newRow("空心圆形") << Tool::Ellipse << kOutlined;
    QTest::newRow("实心圆形") << Tool::Ellipse << kFilled;
}

void CaptureTest::shapeFillsDraggedArea()
{
    QFETCH(Tool, tool);
    QFETCH(int, variant);
    const QImage blank = exported();
    const QPoint start(200, 150);
    // 图形的外缘正好是拖动的范围，线条再粗也不会超出，粗到中间没有空隙时就是实心的。
    for (const auto &[size, width] : {std::pair(QSize(200, 100), 8), std::pair(QSize(20, 12), annotation::kMaxWidth),
                                      std::pair(QSize(3, 3), annotation::kMaxWidth)}) {
        openShape(tool, variant, width);
        const QImage drawn = drawnOnce({start, size});
        const QList<QPoint> pixels = changedPixels(blank, drawn);
        QRect area;
        for (const QPoint &pixel : pixels)
            area |= QRect(pixel, QSize(1, 1));
        const QPoint corner = (start - kSelection.topLeft()) * kScale;
        QCOMPARE(area, QRect(corner, size * kScale));

        const QPoint center = corner + QPoint(size.width(), size.height()) * kScale / 2;
        const bool hollow = variant == kOutlined && width * 2 < size.height();
        QCOMPARE(pixels.contains(center), !hollow);
        if (!hollow)
            continue;
        // 四边正中的线条和设定的一样粗。
        for (const QPoint &offset : {QPoint(corner.x() + width, center.y()), QPoint(center.x(), corner.y() + width)})
            QVERIFY(pixels.contains(offset));
        const int inner = width * kScale;
        QVERIFY(pixels.contains(QPoint(corner.x() + inner - 1, center.y())));
        QVERIFY(!pixels.contains(QPoint(corner.x() + inner + 1, center.y())));
        QVERIFY(pixels.contains(QPoint(center.x(), corner.y() + inner - 1)));
        QVERIFY(!pixels.contains(QPoint(center.x(), corner.y() + inner + 1)));
    }

    // 宽或高太小时看不出是什么图形，当作误点。
    for (const QSize &size : {QSize(1, 1), QSize(200, 0), QSize(2, 100)})
        QCOMPARE(drawnOnce({start, size}), blank);
}

void CaptureTest::shiftDrawsSquareOrCircle()
{
    QFETCH(Tool, tool);
    QFETCH(int, variant);
    openShape(tool, variant);
    const QPoint start(350, 230);
    // 边长取横竖两个方向里拖得更远的那个，四个方向都一样。
    const QList<std::pair<QPoint, QPoint>> drags{
        {{100, 40}, {100, 100}}, {{-40, 90}, {-90, 90}}, {{-100, -30}, {-100, -100}}, {{60, -90}, {90, -90}}};
    for (const auto &[offset, expected] : drags) {
        drag(m_overlay, start, start + expected);
        const QImage regular = exported();
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
        drag(m_overlay, start, start + offset, Qt::ShiftModifier);
        QCOMPARE(exported(), regular);

        // 画完后按住 Shift 拖角上的手柄也一样，对角不动。
        const QPoint moved = start + QPoint(33, 47);
        drag(m_overlay, start + expected, moved);
        QVERIFY(exported() != regular);
        drag(m_overlay, moved, start + offset, Qt::ShiftModifier);
        QCOMPARE(exported(), regular);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void CaptureTest::shapeCanBeResized_data()
{
    QTest::addColumn<QPoint>("from");
    QTest::addColumn<QPoint>("to");
    QTest::addColumn<QRect>("expected");
    QTest::addColumn<Qt::CursorShape>("cursor");
    // 图形一开始是 (200, 150) 到 (400, 250)。
    const auto rect = [](int left, int top, int right, int bottom) {
        return QRect(left, top, right - left, bottom - top);
    };
    QTest::newRow("左上角") << QPoint(200, 150) << QPoint(230, 170) << rect(230, 170, 400, 250) << Qt::SizeFDiagCursor;
    QTest::newRow("右上角") << QPoint(400, 150) << QPoint(430, 170) << rect(200, 170, 430, 250) << Qt::SizeBDiagCursor;
    QTest::newRow("左下角") << QPoint(200, 250) << QPoint(230, 270) << rect(230, 150, 400, 270) << Qt::SizeBDiagCursor;
    QTest::newRow("右下角") << QPoint(400, 250) << QPoint(430, 270) << rect(200, 150, 430, 270) << Qt::SizeFDiagCursor;
    QTest::newRow("左边") << QPoint(200, 200) << QPoint(230, 220) << rect(230, 150, 400, 250) << Qt::SizeHorCursor;
    QTest::newRow("右边") << QPoint(400, 200) << QPoint(430, 220) << rect(200, 150, 430, 250) << Qt::SizeHorCursor;
    QTest::newRow("上边") << QPoint(300, 150) << QPoint(330, 170) << rect(200, 170, 400, 250) << Qt::SizeVerCursor;
    QTest::newRow("下边") << QPoint(300, 250) << QPoint(330, 270) << rect(200, 150, 400, 270) << Qt::SizeVerCursor;
    // 拖过对边或对角后图形翻到另一侧。
    QTest::newRow("右边拖过左边") << QPoint(400, 200) << QPoint(150, 200) << rect(150, 150, 200, 250)
                                  << Qt::SizeHorCursor;
    QTest::newRow("右下角拖过左上角") << QPoint(400, 250) << QPoint(120, 100) << rect(120, 100, 200, 150)
                                      << Qt::SizeFDiagCursor;
}

void CaptureTest::shapeCanBeResized()
{
    QFETCH(QPoint, from);
    QFETCH(QPoint, to);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    for (const Tool tool : {Tool::Rectangle, Tool::Ellipse}) {
        openShape(tool, kOutlined);
        const QImage resized = drawnOnce(expected);
        drag(m_overlay, {200, 150}, {400, 250});
        hover(m_overlay, from);
        QCOMPARE(m_overlay->cursor().shape(), cursor);
        // 手柄是白色的圆点。
        QCOMPARE(shown().pixelColor(from * kScale), QColor(Qt::white));
        QVERIFY(repaintsEverythingChangedBy([&] { drag(m_overlay, from, to); }));
        QVERIFY(looksSame(exported(), resized));
        QTest::keyClick(m_overlay, Qt::Key_Backspace);

        // 边上的手柄只改一个方向，按住 Shift 也一样。
        if (cursor == Qt::SizeHorCursor || cursor == Qt::SizeVerCursor) {
            drag(m_overlay, {200, 150}, {400, 250});
            drag(m_overlay, from, to, Qt::ShiftModifier);
            QVERIFY(looksSame(exported(), resized));
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
        }
    }
}

void CaptureTest::shapeCanBeRotated()
{
    QFETCH(Tool, tool);
    QFETCH(int, variant);
    openShape(tool, variant);
    const QImage upright = drawnOnce({250, 100, 100, 200});
    const QImage resized = drawnOnce({230, 100, 120, 230});

    // 中心是 (300, 200)。鼠标在四角外侧时，指针是两端带箭头、弯成直角的线，拐角朝着图形外面；离开后变回十字。
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage original = exported();
    hover(m_overlay, {150, 100});
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    // 从左上角开始顺时针排列。
    QList<QImage> rotateCursors;
    for (const QPoint &corner : {QPoint(190, 140), QPoint(410, 140), QPoint(410, 260), QPoint(190, 260)}) {
        hover(m_overlay, corner);
        QCOMPARE(m_overlay->cursor().shape(), Qt::BitmapCursor);
        const QImage image = m_overlay->cursor().pixmap().toImage();
        const auto isBlack = [&](const QPointF &offset) {
            const QPointF pos = QTransform().rotate(90 * rotateCursors.size()).map(offset);
            return image.pixelColor(((pos + m_overlay->cursor().hotSpot()) * kScale).toPoint()) == QColor(Qt::black);
        };
        // 左上角的指向 3 点和 6 点，后面几个依次多转 90°。拐角是圆的，里面是空的。
        QVERIFY(isBlack({6, -4}));
        QVERIFY(isBlack({-4, 6}));
        QVERIFY(!isBlack({-4, -4}));
        QVERIFY(!isBlack({4, 4}));
        rotateCursors.append(image);
        hover(m_overlay, {150, 100});
        QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    }
    // 离角更近时调大小，不旋转。
    hover(m_overlay, {405, 255});
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeFDiagCursor);
    hover(m_overlay, {410, 260});
    // 改样式时指针不会变回十字。
    QTest::mouseClick(colorButtons()[1], Qt::LeftButton);
    QCOMPARE(m_overlay->cursor().pixmap().toImage(), rotateCursors[2]);
    QTest::mouseClick(colorButtons()[0], Qt::LeftButton);

    // 斜着的时候画出来的内容都重绘过，转回去和原来一样。(410, 260) 和 (360, 310) 到中心的距离相同。
    QVERIFY(repaintsEverythingChangedBy([&] { drag(m_overlay, {410, 260}, {360, 310}); }));
    const QImage tilted = exported();
    QVERIFY(!looksSame(tilted, original));
    drag(m_overlay, {360, 310}, {410, 260});
    QVERIFY(looksSame(exported(), original));

    // 斜着缩放时对角不动。
    drag(m_overlay, {410, 260}, {360, 310});
    const auto tiltedPoint = [](const QPointF &offset) {
        const qreal degrees = QLineF({300, 200}, {360, 310}).angleTo(QLineF({300, 200}, {410, 260}));
        return (QTransform().rotate(degrees).map(offset) + QPointF(300, 200)).toPoint();
    };
    const QPoint opposite = tiltedPoint({-100, -50});
    const QRect nearOpposite((opposite - QPoint(8, 8) - kSelection.topLeft()) * kScale, QSize(16, 16) * kScale);
    drag(m_overlay, tiltedPoint({100, 50}), tiltedPoint({130, 80}));
    QVERIFY(!looksSame(exported(), tilted));
    if (tool == Tool::Rectangle)
        QVERIFY(looksSame(exported().copy(nearOpposite), tilted.copy(nearOpposite)));
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 顺时针转 90° 后宽高互换，中心不变。
    drag(m_overlay, {200, 150}, {400, 250});
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {190, 140});
    QTest::mouseEvent(QTest::MouseMove, m_overlay, Qt::NoButton, {}, {360, 90});
    // 拖动时指针跟着转，左上角的变成右上角的。
    QVERIFY(looksSame(m_overlay->cursor().pixmap().toImage(), rotateCursors[1]));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {360, 90});
    QVERIFY(looksSame(exported(), upright));
    // 手柄和指针的方向也跟着转。原来的右下角转到了左下角。
    for (const auto &[pos, cursor] :
         {std::pair(QPoint(250, 300), Qt::SizeBDiagCursor), std::pair(QPoint(300, 300), Qt::SizeVerCursor),
          std::pair(QPoint(250, 200), Qt::SizeHorCursor)}) {
        hover(m_overlay, pos);
        QCOMPARE(m_overlay->cursor().shape(), cursor);
    }
    drag(m_overlay, {250, 300}, {230, 330});
    QVERIFY(looksSame(exported(), resized));
}

void CaptureTest::rotationLeavesSelectionEdgesAlone()
{
    // 图形的角离选区的角很近，选区的角仍然可以拖动。
    openShape(Tool::Rectangle, kOutlined);
    drag(m_overlay, kSelection.topLeft() + QPoint(10, 10), {400, 250});
    hover(m_overlay, kSelection.topLeft());
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeFDiagCursor);
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() - QPoint(20, 20));
    QCOMPARE(exported().size(), (kSelection.size() + QSize(20, 20)) * kScale);
}

void CaptureTest::insideOfOutlinedShapeCanBeDrawnOn()
{
    // 圈出来的内容上可以继续画标注，不会拖走圈它的图形。
    for (const Tool tool : {Tool::Rectangle, Tool::Ellipse}) {
        openShape(tool, kOutlined);
        drag(m_overlay, {200, 150}, {400, 250});
        const QImage outer = exported();
        drag(m_overlay, {270, 180}, {330, 220});
        QVERIFY(exported() != outer);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
        QCOMPARE(exported(), outer);
        // 实心的图形里面都能拖动。
        QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
        variantButtons()[kFilled]->click();
        const QImage filled = exported();
        hover(m_overlay, {270, 190});
        QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);
        drag(m_overlay, {270, 190}, {290, 200});
        QVERIFY(exported() != filled);
        drag(m_overlay, {290, 200}, {270, 190});
        QCOMPARE(exported(), filled);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void CaptureTest::smallShapeCanBeMoved()
{
    // 图形很小时只有四角有手柄，边上留出拖动整个图形的地方。
    openShape(Tool::Rectangle, kOutlined);
    const QImage moved = drawnOnce({250, 180, 30, 30});
    drag(m_overlay, {200, 150}, {230, 180});
    drag(m_overlay, {215, 150}, {265, 180});
    QCOMPARE(exported(), moved);
}

void CaptureTest::filledShapeHasNoWidth()
{
    const QPoint blank(150, 120);
    const auto scroll = [&] {
        QWheelEvent event(blank, m_overlay->mapToGlobal(blank), {}, {0, 5 * QWheelEvent::DefaultDeltasPerStep},
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(m_overlay, &event);
    };
    for (const Tool tool : {Tool::Rectangle, Tool::Ellipse}) {
        openShape(tool, kFilled, 7);
        auto *slider = propertyBar()->findChild<QSlider *>();
        QVERIFY(!slider->isEnabled());
        drag(m_overlay, {200, 150}, {400, 250});
        const QImage drawn = exported();
        scroll();
        QCOMPARE(exported(), drawn);
        // 在不能用的滑块上拖动，不会在滑块下面画出标注。那里在选区外，看原来的图形是不是还选中着。
        const QImage screen = shown();
        drag(slider, {10, 5}, {60, 15});
        QCOMPARE(shown(), screen);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);

        // 换回空心时粗细还在。
        variantButtons()[kOutlined]->click();
        QVERIFY(slider->isEnabled());
        QCOMPARE(slider->value(), 7);
        scroll();
        QCOMPARE(slider->value(), 12);
    }
}

void CaptureTest::cornerRadiusCanBeTyped()
{
    // 圆形没有圆角可调。
    openShape(Tool::Ellipse, kFilled);
    QVERIFY(!cornerRadiusInput()->isVisible());
    const QImage circle = drawnOnce({200, 150, 100, 100});

    openShape(Tool::Rectangle, kFilled);
    QVERIFY(cornerRadiusInput()->isVisible());
    QCOMPARE(cornerRadiusInput()->text(), "0");
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {300, 250});
    const auto painted = [&](const QPoint &fromCorner) {
        const QPoint pixel = (QPoint(200, 150) + fromCorner - kSelection.topLeft()) * kScale;
        return exported().pixel(pixel) != blank.pixel(pixel);
    };
    QVERIFY(painted({0, 0}));

    // 点一下选中原来的数值，直接输入新的，选中的矩形马上跟着变。
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "2x0");
    QCOMPARE(cornerRadiusInput()->text(), "20");
    // 圆角半径是 20 时，离角 (3, 3) 的地方在圆弧外面，(8, 8) 在里面。
    QVERIFY(!painted({3, 3}));
    QVERIFY(painted({8, 8}));
    QVERIFY(painted({20, 0}));

    // 点“圆角”两个字没有作用，不会在下面的截图上画标注，也不会取消选中。
    const QImage screen = shown();
    QTest::mouseClick(cornerRadiusInput()->parentWidget(), Qt::LeftButton, {}, {16, 10});
    QCOMPARE(shown(), screen);

    // 再点一下移动光标，不会重新全选。
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QVERIFY(!cornerRadiusInput()->hasSelectedText());
    // 数值最多三位。超过边长的一半时按一半画，正方形就成了圆。
    QTest::keyClick(cornerRadiusInput(), Qt::Key_End);
    QTest::keyClicks(cornerRadiusInput(), "09");
    QCOMPARE(cornerRadiusInput()->text(), "200");
    QVERIFY(looksSame(exported(), circle));

    // 空心矩形的线条在圆角处也一样粗，内侧的圆角按线条的粗细缩小。
    cornerRadiusInput()->selectAll();
    QTest::keyClicks(cornerRadiusInput(), "20");
    variantButtons()[kOutlined]->click();
    propertyBar()->findChild<QSlider *>()->setValue(4);
    QVERIFY(!painted({3, 3}));
    QVERIFY(painted({7, 7}));
    QVERIFY(!painted({9, 9}));
}

void CaptureTest::cornerRadiusInputKeepsKeysToItself()
{
    openShape(Tool::Rectangle, kFilled);
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    auto *input = cornerRadiusInput();

    // 输入数值时，delete 删的是数字，回车和 Esc 结束输入，不会删掉标注或结束截图。
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Escape}) {
        QTest::mouseClick(input, Qt::LeftButton);
        QTest::keyClicks(input, "15");
        QTest::keyClick(input, Qt::Key_Backspace);
        QCOMPARE(input->text(), "1");
        QTest::keyClick(input, Qt::Key_Backspace);
        // 删空的时候还是原来的数值，结束输入后显示出来。
        QCOMPARE(input->text(), "");
        QTest::keyClick(input, key);
        QVERIFY(!input->hasFocus());
        QCOMPARE(input->text(), "1");
        QCOMPARE(finished.count(), 0);
    }
    QVERIFY(exported() != blank);

    // 点截图也会结束输入，之后 delete 删的是标注。
    QTest::mouseClick(input, Qt::LeftButton);
    QTest::keyClicks(input, "0");
    QCOMPARE(exported(), drawn);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {250, 170});
    QVERIFY(!input->hasFocus());
    QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);

    // 输入到一半收起工具，按键也回到截图窗口。
    QTest::mouseClick(input, Qt::LeftButton);
    QVERIFY(input->hasFocus());
    closeTool();
    QVERIFY(!input->hasFocus());
    QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : m_overlay, Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

void CaptureTest::cornerRadiusCanBeDragged()
{
    openShape(Tool::Rectangle, kOutlined);
    const auto typed = [&](const QString &radius) {
        QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
        QTest::keyClicks(cornerRadiusInput(), radius);
        QTest::keyClick(cornerRadiusInput(), Qt::Key_Return);
    };
    typed("25");
    const QImage rounded = drawnOnce({200, 150, 200, 100});
    typed("0");
    drag(m_overlay, {200, 150}, {400, 250});

    // 四角内侧各有一个手柄，拖哪一个都同时改四个圆角，输入框里的数值跟着变。
    const std::array corners{QPoint(200, 150), QPoint(400, 150), QPoint(200, 250), QPoint(400, 250)};
    const auto inside = [](const QPoint &corner, int distance) {
        return corner + QPoint(corner.x() < 300 ? distance : -distance, corner.y() < 200 ? distance : -distance);
    };
    for (const QPoint &corner : corners) {
        hover(m_overlay, inside(corner, 12));
        QCOMPARE(m_overlay->cursor().shape(), Qt::PointingHandCursor);
        QVERIFY(repaintsEverythingChangedBy([&] { drag(m_overlay, inside(corner, 12), inside(corner, 31)); }));
        QCOMPARE(cornerRadiusInput()->text(), "25");
        QCOMPARE(exported(), rounded);
        // 往外拖最小是 0。
        drag(m_overlay, inside(corner, 31), corner - QPoint(10, 10));
        drag(m_overlay, inside(corner, 12), inside(corner, 5));
        QCOMPARE(cornerRadiusInput()->text(), "0");
    }

    // 拖到短边的一半为止。这时上下两个手柄重合，往哪个角拖都能改小。
    for (const QPoint &corner : {corners[0], corners[2]}) {
        drag(m_overlay, inside(corner, 12), inside(corner, 90));
        QCOMPARE(cornerRadiusInput()->text(), "50");
        drag(m_overlay, inside(corner, 50), inside(corner, 31));
        QCOMPARE(exported(), rounded);
        drag(m_overlay, inside(corner, 31), inside(corner, 12));
    }

    // 旋转后手柄还在四角内侧。
    drag(m_overlay, {410, 260}, {240, 310});
    drag(m_overlay, {262, 288}, {281, 269});
    QCOMPARE(cornerRadiusInput()->text(), "25");
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 没有选工具时也能拖。
    typed("0");
    drag(m_overlay, {200, 150}, {400, 250});
    closeTool();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {330, 150});
    drag(m_overlay, inside(corners[0], 12), inside(corners[0], 31));
    QCOMPARE(exported(), rounded);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 矩形太扁时放不下这些手柄，里面留给新的标注。
    openShape(Tool::Rectangle, kOutlined);
    drag(m_overlay, {200, 150}, {400, 180});
    hover(m_overlay, {212, 162});
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
}

void CaptureTest::cornerRadiusIsSaved()
{
    openShape(Tool::Rectangle, kFilled);
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "18");
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QCOMPARE(cornerRadiusInput()->text(), "18");
    QVERIFY(!QSettings().contains("annotation/ellipse/cornerRadius"));

    // 点选另一个矩形时，换成它的圆角。
    drag(m_overlay, {200, 150}, {300, 250});
    drag(m_overlay, {400, 150}, {500, 250});
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "6");
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {250, 200});
    QCOMPARE(cornerRadiusInput()->text(), "18");

    // 设置文件里的数值超出范围时取最近的边界值。
    for (const auto &[saved, expected] : {std::pair(-5, "0"), std::pair(100000, "999")}) {
        QSettings settings;
        settings.setValue("annotation/rectangle/cornerRadius", saved);
        settings.sync();
        openWithSelection();
        QVERIFY(openTool(toolSpec(Tool::Rectangle)));
        QCOMPARE(cornerRadiusInput()->text(), expected);
    }
}

void CaptureTest::spotlightDimsTheRest_data()
{
    QTest::addColumn<int>("variant");
    QTest::newRow("矩形") << 0;
    QTest::newRow("圆形") << 1;
}

void CaptureTest::spotlightDimsTheRest()
{
    QFETCH(int, variant);
    // 每个像素的颜色都不同，亮的地方要和原来的画面完全一样。
    open({gradientFrame()});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage original = exported();
    const QImage screen = shown();

    // 打开工具时没有遮罩。按下鼠标开始画，整个选区盖上遮罩，选区外不变。
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    variantButtons()[variant]->click();
    const int dimming = dimmingSlider()->value();
    QCOMPARE(dimming, 35);
    QCOMPARE(exported(), original);
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150}); }));
    const auto isDimmed = [&](const QImage &image, const QPoint &pixel) {
        const QColor from = original.pixelColor(pixel);
        const auto darker = [&](int channel) { return channel * (100 - dimming) / 100; };
        return sameColor(image.pixelColor(pixel),
                         QColor(darker(from.red()), darker(from.green()), darker(from.blue())));
    };
    const QImage dark = exported();
    for (const QPoint &pixel : {QPoint(0, 0), QPoint(500, 300), QPoint(999, 599)})
        QVERIFY(isDimmed(dark, pixel));
    const QRect outside(QPoint(0, 0), QSize(kScreenSize.width(), kSelection.y() - 30) * kScale);
    QCOMPARE(shown().copy(outside), screen.copy(outside));

    // 画出来的地方没有遮罩，其余地方不变。画的过程中就是这样。
    QTest::mouseEvent(QTest::MouseMove, m_overlay, Qt::NoButton, {}, {400, 250});
    const QImage drawing = exported();
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 250});
    const QImage lit = exported();
    QCOMPARE(lit, drawing);
    const QRect spotlight((QPoint(200, 150) - kSelection.topLeft()) * kScale, QSize(200, 100) * kScale);
    const QRect middle = spotlight.adjusted(80, 50, -80, -50);
    QCOMPARE(lit.copy(middle), original.copy(middle));
    QRect changed;
    for (const QPoint &pixel : changedPixels(dark, lit))
        changed |= QRect(pixel, QSize(1, 1));
    // 圆弧顶点处只露出极少的一点，颜色本来就暗时看不出变化。
    QVERIFY(spotlight.contains(changed));
    QVERIFY(changed.contains(spotlight.adjusted(2, 2, -2, -2)));
    // 矩形的角是圆的，圆形的角离得更远。
    QVERIFY(isDimmed(lit, spotlight.topLeft() + QPoint(4, 4)));
    const QPoint insideCorner = spotlight.topLeft() + QPoint(16, 16);
    QCOMPARE(isDimmed(lit, insideCorner), variant == 1);
    QCOMPARE(lit.pixel(insideCorner) == original.pixel(insideCorner), variant == 0);

    // 屏幕上看到的和导出的一样。骨架和手柄显示在边上，这里只比较中间和远处。
    const QPoint offset = kSelection.topLeft() * kScale;
    const QRect far(QPoint(700, 300), QSize(200, 200));
    for (const QRect &area : {middle, far})
        QVERIFY(changedPixels(shown().copy(area.translated(offset)), lit.copy(area)).isEmpty());
}

void CaptureTest::spotlightsShareOneMask()
{
    const QImage original = exported();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    // 后画的聚光灯不会让前一个变暗，重叠的地方也是亮的。
    drag(m_overlay, {200, 150}, {350, 250});
    drag(m_overlay, {400, 280}, {300, 200});
    const QImage both = exported();
    const auto pixelAt = [](const QPoint &pos) { return (pos - kSelection.topLeft()) * kScale; };
    for (const QPoint &pos : {QPoint(230, 180), QPoint(325, 225), QPoint(380, 265)})
        QCOMPARE(both.pixel(pixelAt(pos)), original.pixel(pixelAt(pos)));
    QVERIFY(both.pixel(pixelAt({150, 100})) != original.pixel(pixelAt({150, 100})));

    // 改深浅时所有聚光灯四周一起变，再点选另一个，深浅也不变。
    dimmingSlider()->setValue(80);
    const QImage darker = exported();
    QVERIFY(darker.pixelColor(pixelAt({150, 100})).red() < both.pixelColor(pixelAt({150, 100})).red());
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {230, 180});
    QCOMPARE(dimmingSlider()->value(), 80);
    QCOMPARE(exported(), darker);
    // 点选中的是第一个，删掉后第二个还在。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported().pixel(pixelAt({230, 180})), darker.pixel(pixelAt({150, 100})));
    QCOMPARE(exported().pixel(pixelAt({380, 265})), original.pixel(pixelAt({380, 265})));
}

void CaptureTest::maskDepthCanBeChanged()
{
    const QImage original = exported();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    drag(m_overlay, {200, 150}, {400, 250});
    // 聚光灯没有粗细、颜色和圆角。
    QVERIFY(dimmingSlider()->isVisible());
    QVERIFY(!propertyBar()->findChild<QSlider *>()->isVisible());
    QVERIFY(!propertyBar()->findChild<ui::ColorControl *>()->isVisible());
    QVERIFY(!cornerRadiusInput()->isVisible());

    // 0 是没有遮罩，100 是全黑。
    QVERIFY(repaintsEverythingChangedBy([&] { dimmingSlider()->setValue(0); }));
    QCOMPARE(exported(), original);
    QVERIFY(repaintsEverythingChangedBy([&] { dimmingSlider()->setValue(100); }));
    QCOMPARE(exported().pixelColor(10, 10), QColor(Qt::black));
    QCOMPARE(exported().pixelColor(400, 240), QColor(Qt::white));

    // 滚轮向上变深，向下变浅，到头为止。
    const auto scroll = [&](int steps) {
        QTest::wheelEvent(m_overlay->windowHandle(), QPoint(150, 100), {0, steps * QWheelEvent::DefaultDeltasPerStep});
    };
    scroll(1);
    QCOMPARE(dimmingSlider()->value(), 100);
    scroll(-2);
    QCOMPARE(dimmingSlider()->value(), 90);
    scroll(1);
    QCOMPARE(dimmingSlider()->value(), 95);
    QVERIFY(std::ranges::any_of(propertyBar()->findChildren<QLabel *>(),
                                [](const QLabel *label) { return label->text() == "95"; }));
    // 有的鼠标一格分几次发送，凑满一格才改变一次。
    for (const int expected : {95, 90}) {
        QTest::wheelEvent(m_overlay->windowHandle(), QPoint(150, 100), {0, -QWheelEvent::DefaultDeltasPerStep / 2});
        QCOMPARE(dimmingSlider()->value(), expected);
    }
    scroll(-50);
    QCOMPARE(dimmingSlider()->value(), 0);
    QCOMPARE(exported(), original);

    // 换到别的工具，二级菜单换回原来的控件，滚轮调的是粗细。
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    QVERIFY(!dimmingSlider()->isVisible());
    QVERIFY(propertyBar()->findChild<ui::ColorControl *>()->isVisible());
    const int width = propertyBar()->findChild<QSlider *>()->value();
    scroll(1);
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), width + 1);
    QCOMPARE(exported(), original);
}

void CaptureTest::maskComesAndGoesWithSpotlights()
{
    const QImage original = exported();
    const ToolSpec &spec = toolSpec(Tool::Spotlight);
    QVERIFY(openTool(spec));
    // 只点一下没有画出聚光灯，松开后遮罩消失。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 200});
    QVERIFY(exported() != original);
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 200}); }));
    QCOMPARE(exported(), original);

    // 画了聚光灯，收起工具后遮罩还在。
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage lit = exported();
    closeTool();
    QCOMPARE(exported(), lit);
    // 没有选工具时点边缘选中它。删掉最后一个聚光灯，遮罩也没有了。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::keyClick(m_overlay, Qt::Key_Backspace); }));
    QCOMPARE(exported(), original);
}

void CaptureTest::insideOfSpotlightCanBeDrawnOn()
{
    const ToolSpec &spec = toolSpec(Tool::Spotlight);
    const ToolSpec &line = toolSpec(Tool::Line);
    const auto pixelAt = [](const QPoint &pos) { return (pos - kSelection.topLeft()) * kScale; };
    // 先画一条从暗处伸进亮处的直线，再画聚光灯。直线在遮罩上面，颜色不变。
    QVERIFY(openTool(line));
    drag(m_overlay, {150, 200}, {250, 200});
    const QRgb lineColor = exported().pixel(pixelAt({160, 200}));
    QVERIFY(openTool(spec));
    drag(m_overlay, {200, 150}, {400, 250});
    QCOMPARE(exported().pixel(pixelAt({160, 200})), lineColor);
    QCOMPARE(exported().pixel(pixelAt({240, 200})), lineColor);

    // 用聚光灯工具时，亮的地方都能拖动它。
    const QImage lit = exported();
    hover(m_overlay, {330, 220});
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);
    drag(m_overlay, {330, 220}, {350, 230});
    QVERIFY(exported() != lit);
    drag(m_overlay, {350, 230}, {330, 220});
    QCOMPARE(exported(), lit);

    // 用别的工具时，在亮的地方画标注，聚光灯不动。
    QVERIFY(openTool(line));
    drag(m_overlay, {300, 220}, {360, 220});
    QCOMPARE(exported().pixel(pixelAt({330, 220})), lineColor);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), lit);

    // 直线和聚光灯的边缘交叉的地方，点中的是上面的直线，不管先画的是哪个。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {200, 200});
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QVERIFY(exported().pixel(pixelAt({160, 200})) != lineColor);
    QCOMPARE(exported().pixelColor(pixelAt({240, 200})), QColor(Qt::white));

    // 点聚光灯的边缘选中它，工具换成聚光灯。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
    QVERIFY(dimmingSlider()->isVisible());
}

void CaptureTest::maskDepthIsSaved()
{
    const auto openedDepth = [&] {
        openWithSelection();
        return openTool(toolSpec(Tool::Spotlight)) ? dimmingSlider()->value() : -1;
    };
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    dimmingSlider()->setValue(70);
    QCOMPARE(openedDepth(), 70);
    // 设置文件里的数值超出范围时取最近的边界值。
    for (const auto &[saved, expected] : {std::pair(-5, 0), std::pair(250, 100)}) {
        QSettings settings;
        settings.setValue("annotation/spotlight/dimming", saved);
        settings.sync();
        QCOMPARE(openedDepth(), expected);
    }
}

// 滑杆左边填充的部分是系统的强调色，不能调时是灰色。
void CaptureTest::sliderIsFilledWithAccentColor()
{
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        for (qsizetype i = 0; i < spec.variants.size(); ++i) {
            if (spec.variants.size() > 1)
                QTest::mouseClick(variantButtons()[i], Qt::LeftButton);
            for (QSlider *slider : propertyBar()->findChildren<QSlider *>()) {
                if (!slider->isVisible())
                    continue;
                slider->setValue(slider->maximum());
                const QColor filled = slider->grab().toImage().pixelColor(10, slider->height() / 2);
                const bool isAccent = sameColor(filled, slider->palette().color(QPalette::Accent));
                QVERIFY2(isAccent == slider->isEnabled(),
                         qPrintable(spec.name + spec.variants[i].name + "：" + filled.name()));
            }
        }
    }
}

void CaptureTest::arrowKeysFineTuneSlider_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<int>("wheelStep");
    QTest::newRow("粗细") << Tool::Line << 1;
    QTest::newRow("遮罩") << Tool::Spotlight << 5;
}

void CaptureTest::arrowKeysFineTuneSlider()
{
    QFETCH(Tool, tool);
    QFETCH(int, wheelStep);
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(tool)));
    drag(m_overlay, {200, 150}, {400, 250});
    QSlider *slider = tool == Tool::Spotlight ? dimmingSlider() : propertyBar()->findChild<QSlider *>();
    slider->setValue(20);
    // 按键发给窗口，由窗口交给当前接收按键的控件。
    const auto press = [this](Qt::Key key) { QTest::keyClick(m_overlay->windowHandle(), key); };

    // 没有动过滑杆时，方向键不改变数值。
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), 20);

    // 用鼠标拖过滑杆，之后上和右加 1，下和左减 1，选中的标注跟着变。
    drag(slider, {slider->width() / 4, slider->height() / 2}, {slider->width() / 2, slider->height() / 2});
    const int dragged = slider->value();
    const QImage before = exported();
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), dragged + 1);
    QVERIFY(exported() != before);
    press(Qt::Key_Right);
    QCOMPARE(slider->value(), dragged + 2);
    press(Qt::Key_Down);
    QCOMPARE(slider->value(), dragged + 1);
    press(Qt::Key_Left);
    QCOMPARE(slider->value(), dragged);
    QCOMPARE(exported(), before);

    // 点一下截图，方向键就不再调整。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {150, 100});
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), dragged);

    // 用滚轮调过以后也一样可以微调。
    QTest::wheelEvent(m_overlay->windowHandle(), QPoint(150, 100), {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(slider->value(), dragged + wheelStep);
    press(Qt::Key_Down);
    QCOMPARE(slider->value(), dragged + wheelStep - 1);

    // 收起工具后方向键不再调整。
    closeTool();
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), dragged + wheelStep - 1);

    // 调过滑杆以后，delete 仍然删除选中的标注，Esc 仍然退出截图。
    QVERIFY(openTool(toolSpec(tool)));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, tool == Tool::Spotlight ? QPoint(300, 150) : QPoint(300, 200));
    drag(slider, {slider->width() / 2, slider->height() / 2}, {slider->width() / 4, slider->height() / 2});
    QVERIFY(exported() != blank);
    press(Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    press(Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

void CaptureTest::mosaicRectangle()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(variantButtons()[0]->isChecked());
    QVERIFY(!colorButtons().first()->isVisible());
    QVERIFY(cornerRadiusInput()->isVisible());
    auto *blocks = propertyBar()->findChild<QSlider *>("blockSize");
    QVERIFY(blocks && blocks->isVisible());
    QCOMPARE(blocks->minimum(), 16);
    QCOMPARE(blocks->value(), 32);
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage original = exported();
    blocks->setValue(16);
    const QImage smaller = exported();
    QVERIFY(smaller != original);
    // 最小档每个 16×16 逻辑像素的块只显示一种颜色，下一块单独取色。
    const QRect cell((QPoint(240, 192) - kSelection.topLeft()) * kScale, QSize(16, 16) * kScale);
    QImage solid = smaller.copy(cell);
    solid.fill(smaller.pixel(cell.center()));
    QCOMPARE(smaller.copy(cell), solid);
    QVERIFY(smaller.pixel(cell.center() + QPoint(cell.width(), 0)) != smaller.pixel(cell.center()));
    QTest::wheelEvent(m_overlay->windowHandle(), {150, 120}, {0, 120});
    QCOMPARE(blocks->value(), 17);
    blocks->setValue(32);
    QCOMPARE(exported(), original);

    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "24");
    const QPoint corner(204, 144);
    QCOMPARE(exported().pixel(corner), blank.pixel(corner));
    QVERIFY(original.pixel(corner) != blank.pixel(corner));
    drag(m_overlay, {410, 260}, {240, 310});
    const QImage rotated = exported();
    QCOMPARE(rotated.pixel(220, 240), blank.pixel(220, 240));
    QVERIFY(rotated.pixel(400, 100) != blank.pixel(400, 100));
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
}

void CaptureTest::mosaicBrush_data()
{
    QTest::addColumn<int>("variant");
    QTest::newRow("像素块") << 0;
    QTest::newRow("噪点色块") << 1;
}

void CaptureTest::mosaicBrush()
{
    QFETCH(int, variant);
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[variant]->click();
    const QImage blank = exported();
    const QImage filled = drawnOnce({150, 110, 350, 220});
    auto *brush = propertyBar()->findChild<QToolButton *>("brush");
    QVERIFY(brush && brush->isVisible());
    QTest::mouseClick(brush, Qt::LeftButton);
    QVERIFY(!cornerRadiusInput()->isVisible());
    QCOMPARE(colorButtons().first()->isVisible(), variant == 1);
    auto *blocks = propertyBar()->findChild<QSlider *>("blockSize");
    QVERIFY(blocks);
    QCOMPARE(blocks->isVisible(), variant == 0);
    auto *width = propertyBar()->findChild<QSlider *>();
    QVERIFY(width->isVisible());
    width->setValue(29);
    hover(m_overlay, {200, 200});
    const QImage cursor = m_overlay->cursor().pixmap().toImage();
    QTest::wheelEvent(m_overlay->windowHandle(), {200, 200}, {0, 120});
    QCOMPARE(width->value(), 30);
    QCOMPARE(blocks->value(), 32);
    QVERIFY(m_overlay->cursor().pixmap().toImage() != cursor);

    // 点一下也能补洞，快速折返时两次鼠标事件之间不能漏画。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {200, 200});
    const QImage dot = exported();
    QCOMPARE(dot.pixel(200, 268), filled.pixel(200, 268));
    QVERIFY(dot.pixel(200, 268) != blank.pixel(200, 268));
    QCOMPARE(dot.pixel(200, 272), blank.pixel(200, 272));
    QVERIFY(repaintsEverythingChangedBy([&] {
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 200});
        QTest::mouseMove(m_overlay, {440, 200});
        QTest::mouseMove(m_overlay, {440, 260});
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 260});
    }));
    const QImage bent = exported();
    QCOMPARE(bent.pixel(630, 360), filled.pixel(630, 360));
    QCOMPARE(bent.pixel(420, 320), blank.pixel(420, 320));
    const QRect strip(220, 214, 440, 52);
    QCOMPARE(bent.copy(strip), filled.copy(strip));
    drag(m_overlay, {440, 200}, {200, 200});
    QCOMPARE(exported(), bent);
    for (int y = 180; y <= 240; y += 12)
        drag(m_overlay, {200, y}, {440, y + 8});
    const QRect inside(220, 200, 440, 120);
    const QImage painted = exported();
    QCOMPARE(painted.copy(inside), filled.copy(inside));
    QVERIFY(
        changedPixels(shown().copy(inside.translated(kSelection.topLeft() * kScale)), filled.copy(inside)).isEmpty());

    // 改粗细、改样式、删除和换工具后点击，都不能改动已经画完的笔迹。
    width->setValue(8);
    variantButtons()[1 - variant]->click();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), painted);
    QVERIFY(openTool(toolSpec(Tool::Line)));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {280, 200});
    QTest::keyClick(m_overlay, Qt::Key_Delete);
    QCOMPARE(exported(), painted);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(brush->isChecked());
    auto *rectangle = propertyBar()->findChild<QToolButton *>("rectangle");
    QVERIFY(rectangle);
    QTest::mouseClick(rectangle, Qt::LeftButton);
    QVERIFY(cornerRadiusInput()->isVisible());
    QVERIFY(drawnOnce({170, 130, 250, 120}) != painted);
    QCOMPARE(exported(), painted);
}

void CaptureTest::continuousMosaicStroke()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    const QImage filled = drawnOnce({150, 100, 380, 250});
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150});
    // 一笔往返填满整片区域，每一行折返时都检查已涂部分。
    for (int row = 0; row < 16; ++row) {
        const int y = 150 + row * 10;
        for (int i = 0; i <= 60; ++i) {
            const int x = row % 2 ? 500 - 5 * i : 200 + 5 * i;
            QTest::mouseEvent(QTest::MouseMove, m_overlay, Qt::NoButton, {}, {x, y});
            m_overlay->repaint(QRect(x - 25, y - 25, 50, 50));
        }
        const QRect strip(200, (y - 80) * kScale, 600, 10);
        QCOMPARE(exported().copy(strip), filled.copy(strip));
    }
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {200, 300});
    const QRect area(200, 140, 600, 300);
    QCOMPARE(exported().copy(area), filled.copy(area));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(QGuiApplication::clipboard()->image().copy(area), filled.copy(area));
}

void CaptureTest::mosaicModeAfterReselecting()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage box = exported();
    auto *brush = propertyBar()->findChild<QToolButton *>("brush");
    QVERIFY(brush);
    QTest::mouseClick(brush, Qt::LeftButton);
    variantButtons()[0]->click();
    QCOMPARE(exported(), box);
    closeTool();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 200});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(cornerRadiusInput()->isVisible());
    QVERIFY(!brush->isChecked());
    QVERIFY(variantButtons()[1]->isChecked());
    QTest::mouseClick(brush, Qt::LeftButton);
    variantButtons()[0]->click();
    drag(m_overlay, {300, 200}, {450, 200});
    const QImage painted = exported();
    // 白色截图的平均色仍是白色，笔迹应覆盖下层蓝色矩形。
    QCOMPARE(painted.pixel(400, 240), qRgb(255, 255, 255));
    QCOMPARE(painted.pixel(250, 180), box.pixel(250, 180));
    QTest::keyClick(m_overlay, Qt::Key_Delete);
    QCOMPARE(exported(), painted);
}

void CaptureTest::mosaicSuppressesFineDetail()
{
    QSettings().setValue("annotation/mosaic/blockSize", 1);
    auto frame = plainFrame();
    frame.image = QImage(kScreenSize, QImage::Format_RGB32);
    frame.image.setColorSpace(QColorSpace::SRgb);
    frame.image.fill(Qt::red);
    // 选区内黑白相间的细线。即使拖到边缘，也不能把选区外的红色带进来。
    for (int x = 100; x < 300; ++x)
        for (int y = 80; y < 180; ++y)
            frame.image.setPixel(x, y, x % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
    open({frame});
    drag(m_overlay, {100, 80}, {300, 180});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    auto *blocks = propertyBar()->findChild<QSlider *>("blockSize");
    QVERIFY(blocks);
    QCOMPARE(blocks->value(), 16);
    drag(m_overlay, {85, 65}, {315, 195});
    const QImage covered = exported();
    // 等宽黑白细线混成深浅略有不同的中灰，选区外的红色不能混入边缘。
    // 取色是随机的，这里的范围是理论波动的 5 倍以上，正常情况不会超出。
    qint64 sum = 0;
    for (int y = 0; y < covered.height(); ++y) {
        for (int x = 0; x < covered.width(); ++x) {
            const QRgb pixel = covered.pixel(x, y);
            QCOMPARE(qRed(pixel), qGreen(pixel));
            QCOMPARE(qGreen(pixel), qBlue(pixel));
            QVERIFY(std::abs(qRed(pixel) - 128) < 115);
            sum += qRed(pixel);
        }
    }
    QVERIFY(std::abs(sum / (covered.width() * covered.height()) - 128) < 15);
    blocks->setValue(52);
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(propertyBar()->findChild<QSlider *>("blockSize")->value(), 52);
}

void CaptureTest::mosaicKeepsMutedColors()
{
    // 冷灰、暖灰、近中性灰、橙色和纯灰。每条 96 个逻辑像素，恰好容纳三个默认块。
    const std::array colors{qRgb(120, 130, 140), qRgb(140, 130, 120), qRgb(126, 129, 129), qRgb(200, 100, 50),
                            qRgb(128, 128, 128)};
    auto frame = plainFrame();
    const QPoint origin(128, 96);
    QPainter painter(&frame.image);
    for (int i = 0; i < int(colors.size()); ++i)
        painter.fillRect(QRect(128 + i * 96, 96, 96, 256), QColor::fromRgb(colors[i]));
    painter.end();
    open({frame});
    drag(m_overlay, origin, {608, 352});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    drag(m_overlay, {110, 80}, {620, 366});
    // 每条中间那一列块的四周都是同一种颜色，应逐像素保留原色，包括只有少量色差的灰色。
    const QImage covered = exported();
    for (int i = 0; i < int(colors.size()); ++i) {
        const QImage middle = covered.copy(QRect(QPoint(i * 96 + 32, 0) * kScale, QSize(32, 256) * kScale));
        QImage expected = middle;
        expected.fill(colors[i]);
        QCOMPARE(middle, expected);
    }
}

void CaptureTest::mosaicStaysPutWhenCropping()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    drag(m_overlay, {90, 70}, {630, 230});
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    drag(m_overlay, {80, 285}, {670, 315});
    closeTool();
    const QImage initial = exported();
    // 从左上角扩选，拖动中和松手后，原来可见的每个像素都应保持不变。
    const QPoint expanded(39, 43);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, kSelection.topLeft());
    QTest::mouseMove(m_overlay, expanded);
    const QRect original((kSelection.topLeft() - expanded) * kScale, initial.size());
    QCOMPARE(exported().copy(original), initial);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, expanded);
    QCOMPARE(exported().copy(original), initial);
    // 再露出右边的矩形和笔迹，缩小到穿过打码区域，最后恢复。
    drag(m_overlay, {600, 380}, {690, 391});
    const QImage wide = exported();
    QCOMPARE(wide.copy(original), initial);
    const QPoint edge = (QPoint(621, 300) - expanded) * kScale;
    QVERIFY(wide.pixel(edge) != gradientFrame().image.pixel(QPoint(621, 300) * kScale));
    drag(m_overlay, {690, 391}, {475, 301});
    const QImage cropped = exported();
    QCOMPARE(cropped, wide.copy(cropped.rect()));
    drag(m_overlay, {475, 301}, {690, 391});
    QCOMPARE(exported(), wide);
    // 移动选区后，屏幕与导出的共同区域也要对齐。
    drag(m_overlay, {160, 260}, {177, 267});
    const QRect overlap(200, 120, 330, 170);
    const QRect reference((overlap.topLeft() - expanded) * kScale, overlap.size() * kScale);
    QCOMPARE(exported().copy(reference.translated(-QPoint(17, 7) * kScale)), wide.copy(reference));
    QVERIFY(changedPixels(shown().copy(QRect(overlap.topLeft() * kScale, reference.size())), wide.copy(reference))
                .isEmpty());
}

void CaptureTest::mosaicSamplesSurroundings()
{
    auto frame = plainFrame();
    QPainter painter(&frame.image);
    // 正中间一块是白色，四周一圈是黑色，再往外是白色。
    painter.fillRect(QRect(128, 128, 96, 96), Qt::black);
    painter.fillRect(QRect(160, 160, 32, 32), Qt::white);
    painter.end();
    const auto cover = [&] {
        openWithSelection(frame);
        openTool(toolSpec(Tool::Mosaic));
        drag(m_overlay, {110, 90}, {350, 260});
        return exported();
    };
    const auto at = [](const QImage &image, const QPoint &pos) {
        return image.pixel((pos - kSelection.topLeft()) * kScale);
    };
    const QImage first = cover();
    // 中间的块混进了四周的黑色，看不出它原来是纯白。远处的块四周都是白色，仍是白色。
    const QRgb center = at(first, {176, 176});
    QVERIFY(qRed(center) > 0 && qRed(center) < 170);
    QCOMPARE(at(first, {304, 176}), qRgb(255, 255, 255));
    // 每次截图重新随机取色，同样的内容打出来不一样，无法照着算一遍来比对。
    QVERIFY(cover() != first);
}

void CaptureTest::noiseGridOnRetina()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    drag(m_overlay, {204, 156}, {396, 252});
    const QImage image = exported();
    const QPoint origin = (QPoint(204, 156) - kSelection.topLeft()) * kScale;
    // 2 倍屏上每格 12×12 个物理像素。避开圆角和缝隙，格内纯色，横纵相邻格能看到明暗变化。
    int horizontal = 0;
    int vertical = 0;
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 32; ++x) {
            const QPoint center = origin + QPoint(x * 12 + 6, y * 12 + 6);
            const QRgb shade = image.pixel(center);
            for (int i = -4; i < 4; ++i) {
                QCOMPARE(image.pixel(center + QPoint(i, 0)), shade);
                QCOMPARE(image.pixel(center + QPoint(0, i)), shade);
            }
            if (x > 0 && image.pixel(center - QPoint(12, 0)) != shade)
                ++horizontal;
            if (y > 0 && image.pixel(center - QPoint(0, 12)) != shade)
                ++vertical;
        }
    }
    QVERIFY(horizontal > 32 * 16 * 3 / 4);
    QVERIFY(vertical > 32 * 16 * 3 / 4);
}

void CaptureTest::blackNoiseUsesDarkGrays()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    QCOMPARE(colorButtons()[5]->toolTip(), "#000000");
    QTest::mouseClick(colorButtons()[5], Qt::LeftButton);
    drag(m_overlay, {144, 156}, {552, 216});
    const QRect area((QPoint(144, 156) - kSelection.topLeft()) * kScale, QSize(408, 60) * kScale);
    const QImage black = exported().copy(area);
    QCOMPARE(black.size(), area.size());
    // 整块看上去仍是黑色，且在彩色底图上保持中性深灰。
    for (int y = 6; y < black.height(); y += 12) {
        for (int x = 6; x < black.width(); x += 12) {
            const QRgb pixel = black.pixel(x, y);
            QCOMPARE(qAlpha(pixel), 255);
            QCOMPARE(qRed(pixel), qGreen(pixel));
            QCOMPARE(qGreen(pixel), qBlue(pixel));
            QVERIFY(qRed(pixel) < 48);
        }
    }
    QTest::mouseClick(colorButtons()[0], Qt::LeftButton);
    QTest::mouseClick(colorButtons()[5], Qt::LeftButton);
    QCOMPARE(exported().copy(area), black);
}

void CaptureTest::noiseAdaptsToLightness()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    drag(m_overlay, {144, 156}, {552, 216});
    const QRect area((QPoint(144, 156) - kSelection.topLeft()) * kScale, QSize(408, 60) * kScale);
    // 通过自定义颜色逐步改变底色。同一格应连续变化，纯黑和纯白也要有比缝隙亮和比缝隙暗的方格。
    QImage previous;
    int last = 0;
    for (int level : {0, 1, 16, 32, 48, 64, 80, 96, 128, 160, 176, 192, 208, 224, 240, 254, 255}) {
        typeColor(QColor(level, level, level).name());
        const QImage current = exported().copy(area);
        const int gap = qRed(current.pixel(0, 0));
        int darkest = 255;
        int lightest = 0;
        int darker = 0;
        int lighter = 0;
        int cells = 0;
        for (int y = 6; y < current.height(); y += 12) {
            for (int x = 6; x < current.width(); x += 12) {
                const int shade = qRed(current.pixel(x, y));
                darkest = std::min(darkest, shade);
                lightest = std::max(lightest, shade);
                darker += shade < gap;
                lighter += shade > gap;
                ++cells;
                if (!previous.isNull())
                    QVERIFY(std::abs(shade - qRed(previous.pixel(x, y))) <= level - last + 2);
            }
        }
        QVERIFY(lightest - darkest >= 16);
        QVERIFY(darker > cells / 3 && lighter > cells / 3);
        previous = current;
        last = level;
    }
}

void CaptureTest::noiseCoversOriginal()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    QVERIFY(colorButtons().first()->isVisible());
    QCOMPARE(colorButtons().first()->toolTip(), "#165eff");
    QVERIFY(!propertyBar()->findChild<QSlider *>("blockSize")->isVisible());
    drag(m_overlay, {200, 150}, {400, 250});
    const QRect area(200, 140, 400, 200);
    const QImage blue = exported().copy(area);
    QImage white = blue;
    white.fill(Qt::white);
    QSet<QRgb> shades;
    for (int y = 0; y < blue.height(); ++y)
        for (int x = 0; x < blue.width(); ++x)
            shades.insert(blue.pixel(x, y));
    QVERIFY(shades.size() >= 8);
    const QColor base = ui::fromSRgb(QColorSpace::DisplayP3).map(QColor("#165eff"));
    QVERIFY(sameColor(mainColor(blue, changedPixels(white, blue)), QColor("#165eff")));
    for (QRgb shade : shades) {
        QCOMPARE(qAlpha(shade), 255);
        QVERIFY(std::abs(qBlue(shade) - base.blue()) < 35);
    }
    QTest::mouseClick(colorButtons()[1], Qt::LeftButton);
    const QImage orange = exported().copy(area);
    QVERIFY(orange != blue);
    QVERIFY(orange.pixelColor(100, 100).red() > 200);
    QTest::mouseClick(colorButtons()[0], Qt::LeftButton);
    QCOMPARE(exported().copy(area), blue);

    // 换掉每个底图像素，连边缘和色块缝隙的导出结果也必须完全一致。
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(variantButtons()[1]->isChecked());
    drag(m_overlay, {200, 150}, {400, 250});
    QCOMPARE(exported().copy(area), blue);
}

void CaptureTest::savedStylesStayReadable()
{
    // 用户的设置文件里存着工具名和样式序号。已有的行不能改名、删除或调换顺序，新样式只能加在后面。
    const QList<std::pair<QString, QStringList>> published{
        {"arrow", {":/icons/arrow.svg", ":/icons/arrow-tapered.svg"}},
        {"line", {":/icons/line.svg", ":/icons/line-wavy.svg"}},
        {"highlighter", {":/icons/highlighter.svg"}},
        {"rectangle", {":/icons/rectangle.svg", ":/icons/rectangle-filled.svg"}},
        {"ellipse", {":/icons/ellipse.svg", ":/icons/ellipse-filled.svg"}},
        {"spotlight", {":/icons/rectangle.svg", ":/icons/ellipse.svg"}},
        {"mosaic", {":/icons/mosaic.svg", ":/icons/noise.svg"}},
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

void CaptureTest::panelsFitAfterSwitchingTools()
{
    // 每种工具画一个粗细不同的标注，上下排开。
    const auto start = [](int i) { return QPoint(200, 120 + i * 30); };
    for (int i = 0; i < toolSpecs().size(); ++i) {
        QVERIFY(openTool(toolSpecs()[i]));
        propertyBar()->findChild<QSlider *>()->setValue(5 + i);
        draw(toolSpecs()[i], start(i), start(i) + QPoint(200, 10));
    }
    // 点选另一种标注时，二级菜单一直开着，原地换成另一种工具的按钮。宽度随内容变化，高度都一样。
    QSet<int> heights;
    for (int i = 0; i < toolSpecs().size(); ++i) {
        // 序号在松开鼠标的地方，其他标注从起点画到那里。
        const QPoint offset = toolSpecs()[i].tool == Tool::Number ? QPoint(200, 10) : QPoint(100, 0);
        QTest::mouseClick(m_overlay, Qt::LeftButton, {}, start(i) + offset);
        // 没有主动显示的按钮在这之后才显示，菜单的尺寸要已经算上它们。
        QCoreApplication::processEvents();
        const auto *active = [&]() -> const ToolSpec * {
            for (const QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
                if (button->isChecked())
                    return &*std::ranges::find(toolSpecs(), button->defaultAction()->text(), &ToolSpec::name);
            }
            return nullptr;
        }();
        QCOMPARE(active, &toolSpecs()[i]);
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

void CaptureTest::propertyBarIsEvenlyPadded()
{
    // 菜单左右两边到第一个看得见的内容有多宽。边框和圆角附近不算。
    const auto visiblePadding = [](QWidget *panel) {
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
        const QByteArray actual = QStringLiteral("%1：左 %2，右 %3").arg(spec.name).arg(left).arg(right).toUtf8();
        // 滑杆两端画到哪里各种系统样式不同，可以差 1 像素。
        QVERIFY2(std::abs(right - 12) <= 1, actual);
        // 有样式按钮时，左边是按钮的底色，离边缘近一些。
        if (spec.variants.size() == 1)
            QVERIFY2(std::abs(left - right) <= 1, actual);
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
    openShape(Tool::Rectangle, kOutlined);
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
        if (!spec.hasColor)
            continue;
        QVERIFY(openTool(spec));
        for (const auto &[button, expected] :
             {std::pair(1, QColor(0xff, 0x7d, 0x00)), std::pair(0, spec.defaultStyle.color)}) {
            QTest::mouseClick(colorButtons()[button], Qt::LeftButton);
            QCOMPARE(colorButtons()[button]->toolTip(), expected.name());
            draw(spec, {200, 150}, {420, 260});
            const QColor color = mainColor(exported(), changedPixels(blank, exported()));
            QVERIFY2(sameColor(color, expected), qPrintable("导出的颜色是 " + color.name()));
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
        }
    }
}

void CaptureTest::commonColorsAreListedInOrder()
{
    // 灰色的画面，黑色和白色都看得出来。
    open({makeFrame({}, [](int, int) { return qRgb(128, 128, 128); })});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    // 第一个是工具的默认颜色，后面是橙、绿、蓝、白、黑，最后是自定义颜色。荧光笔没有白和黑。
    const QStringList common{"#ff7d00", "#00b42a", "#165eff", "#ffffff", "#000000"};
    for (const ToolSpec &spec : toolSpecs()) {
        if (!spec.hasColor)
            continue;
        QVERIFY(openTool(spec));
        QStringList listed;
        for (const QAbstractButton *button : colorButtons())
            listed.append(button->toolTip());
        QCOMPARE(listed,
                 QStringList{spec.defaultStyle.color.name()}
                     + (spec.tool == Tool::Highlighter ? common.first(3) : common) + QStringList{"自定义颜色"});
        // 色块的数量变了，菜单的大小跟着变。
        QCOMPARE(propertyBar()->size(), propertyBar()->sizeHint());
    }

    QVERIFY(openTool(toolSpec(Tool::Line)));
    const QImage blank = exported();
    for (int i = 0; i < common.size(); ++i) {
        QTest::mouseClick(colorButtons()[i + 1], Qt::LeftButton);
        drag(m_overlay, {200, 150}, {420, 260});
        const QColor color = mainColor(exported(), changedPixels(blank, exported()));
        QVERIFY2(sameColor(color, QColor(common[i])), qPrintable("导出的颜色是 " + color.name()));
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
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
void CaptureTest::customColorsCanBeReused()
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
    typeColor("#00b42a");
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

void CaptureTest::recentColorsAreLimited()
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
void CaptureTest::replacedColorCanBeFoundAgain()
{
    QSettings().setValue("annotation/arrow/color", "#123456");
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    typeColor("#654321");
    QCOMPARE(recentColorNames(openColorPicker()), (QStringList{"#654321", "#123456"}));
}

QList<QAbstractButton *> CaptureTest::colorButtons(const QWidget *menu)
{
    QList<QAbstractButton *> buttons =
        menu->findChild<ui::ColorControl *>()->findChildren<QAbstractButton *>(Qt::FindDirectChildrenOnly);
    std::ranges::sort(buttons, {}, &QWidget::x);
    return buttons;
}

QWidget *CaptureTest::openColorPicker(const QWidget *menu)
{
    QTest::mouseClick(colorButtons(menu).last(), Qt::LeftButton);
    return QApplication::activePopupWidget();
}

void CaptureTest::typeColor(const QString &color) const
{
    auto *input = openColorPicker()->findChild<QLineEdit *>();
    input->setText(color);
    QTest::keyClick(input, Qt::Key_Return);
}

QList<QAbstractButton *> CaptureTest::recentColors(const QWidget *picker)
{
    QList<QAbstractButton *> buttons = picker->findChildren<QAbstractButton *>();
    std::ranges::sort(buttons, {}, &QWidget::x);
    return buttons;
}

QStringList CaptureTest::recentColorNames(const QWidget *picker)
{
    QStringList names;
    for (const QAbstractButton *button : recentColors(picker))
        names.append(button->toolTip());
    return names;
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
        if (isShape(spec.tool) || isPlacedByClick(spec.tool))
            continue;
        const QColor color = spec.defaultStyle.color;
        const int width = spec.defaultStyle.width;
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
        QTest::mouseClick(colorButtons()[2], Qt::LeftButton);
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

void CaptureTest::shapesUseCrosshair()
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

// 和 kSelection 一样大的选区里，文字画出来的范围，坐标是截图窗口的逻辑像素，往外取整。
QRect changedArea(const QImage &before, const QImage &after)
{
    QRect area;
    for (const QPoint &pixel : changedPixels(before, after))
        area |= QRect(pixel / kScale, QSize(1, 1));
    return area.translated(kSelection.topLeft());
}

const QString kLongText = QStringLiteral("这一段文字很长，一行放不下，到了边上要自动换行 and long words wrap too");

void CaptureTest::textIsTypedAtClick()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const QPoint point(250, 200);
    QVERIFY(openTool(toolSpec(Tool::Text)));
    // 默认字号是 20，鼠标在能输入的地方是文字指针。
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 20);
    hover(m_overlay, point);
    QCOMPARE(m_overlay->cursor().shape(), Qt::IBeamCursor);

    const QImage untouched = shown();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, point);
    QTextEdit *editor = textEditor();
    QVERIFY(editor && editor->hasFocus());
    // 还没输入时看得到框和手柄，截图里没有它们。光标在点击的位置。
    QVERIFY(shown() != untouched);
    QCOMPARE(exported(), blank);
    const QPoint caret = editor->viewport()->mapTo(m_overlay, editor->cursorRect().center());
    QVERIFY2((caret - point).manhattanLength() <= 4, qPrintable(QStringLiteral("%1,%2").arg(caret.x()).arg(caret.y())));

    // 回车换行，不会复制截图。
    typeText("第一行");
    const QRect oneLine = changedArea(blank, exported());
    QTest::keyClick(editor, Qt::Key_Return);
    QTest::keyClicks(editor, "line 2");
    QCOMPARE(finished.count(), 0);
    const QImage typing = exported();
    QVERIFY(changedArea(blank, typing).height() > oneLine.height() * 3 / 2);

    // 第一次按 Esc 只结束输入，画出来的内容不变，文字仍然选中，按 delete 删除。
    QTest::keyClick(editor, Qt::Key_Escape);
    QVERIFY(!textEditor());
    QCOMPARE(finished.count(), 0);
    QCOMPARE(exported(), typing);
    const auto count = [&](const QColor &wanted) {
        const QColor color = ui::fromSRgb(QColorSpace::DisplayP3).map(wanted);
        return std::ranges::count_if(changedPixels(blank, typing),
                                     [&](const QPoint &pixel) { return sameColor(typing.pixelColor(pixel), color); });
    };
    // 红字，四周有白色描边。
    QVERIFY(count(ui::kPrimaryColor) > 200);
    QVERIFY(count(Qt::white) > 200);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

void CaptureTest::textInDraggedBoxWraps()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Text)));
    const QRect box(250, 120, 200, 200);
    // 拖的时候就看得到框。
    const QImage untouched = shown();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, box.topLeft());
    QTest::mouseMove(m_overlay, box.topLeft() + QPoint(200, 200));
    QVERIFY(shown() != untouched);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, box.topLeft() + QPoint(200, 200));
    QVERIFY(textEditor());

    typeText(kLongText);
    const QRect wrapped = changedArea(blank, exported());
    QVERIFY(box.contains(wrapped));
    QVERIFY(wrapped.width() > box.width() * 3 / 4);
    QVERIFY(wrapped.height() > 60);
    // 没有空格的长串也换行。
    typeText(QString(60, 'w'));
    QVERIFY(changedArea(blank, exported()).right() <= box.right());
    // 内容比框高时框往下长，宽度不变。
    typeText(kLongText);
    const QRect taller = changedArea(blank, exported());
    QVERIFY(taller.bottom() > box.bottom());
    QVERIFY(taller.left() >= box.left() && taller.right() <= box.right());
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 拖的过程中滚动滚轮改字号，框还是拖动的范围。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, box.topLeft());
    QTest::mouseMove(m_overlay, box.center());
    QTest::wheelEvent(m_overlay->windowHandle(), box.center(), {0, QWheelEvent::DefaultDeltasPerStep});
    QTest::mouseMove(m_overlay, box.topLeft() + QPoint(200, 200));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, box.topLeft() + QPoint(200, 200));
    typeText(kLongText);
    const QRect scrolled = changedArea(blank, exported());
    QVERIFY(box.contains(scrolled) && scrolled.left() < box.left() + 20 && scrolled.top() < box.top() + 30);
}

void CaptureTest::textStaysInsideSelection_data()
{
    QTest::addColumn<QPoint>("point");
    const int right = kSelection.x() + kSelection.width();
    const int bottom = kSelection.y() + kSelection.height();
    QTest::newRow("左边") << QPoint(kSelection.x() + 10, 200);
    QTest::newRow("中间") << kSelection.center();
    QTest::newRow("右边缘") << QPoint(right - 12, 200);
    QTest::newRow("下边缘") << QPoint(200, bottom - 10);
    QTest::newRow("右下角") << QPoint(right - 10, bottom - 10);
    QTest::newRow("上边缘") << QPoint(200, kSelection.y() + 8);
    QTest::newRow("选区外") << QPoint(right + 100, 200);
}

void CaptureTest::textStaysInsideSelection()
{
    QFETCH(QPoint, point);
    const QImage blank = exported();
    clickAndType(point, {});
    // 一个字一个字输入，输入框始终整个在选区里。
    for (const QChar &character : kLongText) {
        typeText(character);
        const QRect editor(textEditor()->mapTo(m_overlay, QPoint()), textEditor()->size());
        QVERIFY(kSelection.contains(editor));
    }
    const QRect text = changedArea(blank, exported());
    // 贴着边缘时也不会挤成一列，至少能放下 8 个字。
    QVERIFY2(text.width() >= 160, qPrintable(QString::number(text.width())));

    // 把选区拖大，露不出被截掉的部分：文字本来就完整。
    closeTool();
    const QImage before = exported();
    const QPoint corner(kSelection.x() + kSelection.width(), kSelection.y() + kSelection.height());
    drag(m_overlay, corner, corner + QPoint(80, 80));
    QCOMPARE(exported().copy(before.rect()), before);
    QImage plain(exported().size(), exported().format());
    plain.fill(Qt::white);
    plain.setColorSpace(exported().colorSpace());
    QCOMPARE(changedArea(plain, exported()), text);
}

void CaptureTest::draggedBoxIsKeptInsideSelection()
{
    const QImage blank = exported();
    const int right = kSelection.x() + kSelection.width();
    QVERIFY(openTool(toolSpec(Tool::Text)));
    // 大部分在选区里：左边不动，在选区的边上换行。
    drag(m_overlay, {right - 300, 150}, {right + 100, 200});
    typeText(kLongText);
    QRect text = changedArea(blank, exported());
    QVERIFY(text.left() >= right - 300 && text.left() < right - 280);
    QVERIFY(text.right() < right && text.width() > 240);
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 只有窄窄一条在选区里：整个框往里挪，宽度够输入。
    drag(m_overlay, {right - 20, 150}, {right + 200, 200});
    typeText(kLongText);
    text = changedArea(blank, exported());
    QVERIFY(text.right() < right && text.width() >= 160);
}

void CaptureTest::textMakesRoomAsItGrows()
{
    const QImage blank = exported();
    const int right = kSelection.x() + kSelection.width();
    clickAndType({right - 120, 200}, "一二");
    const int left = changedArea(blank, exported()).left();
    // 右边放得下时位置不动，放不下以后往左让，删短了又回到点击的地方。
    typeText("三四五六七八");
    QVERIFY(changedArea(blank, exported()).left() < left);
    for (int i = 0; i < 6; ++i)
        QTest::keyClick(textEditor(), Qt::Key_Backspace);
    QCOMPARE(changedArea(blank, exported()).left(), left);
    // 行尾的空格也占位置，光标不会跑到框外面。
    QTest::keyClicks(textEditor(), "          ");
    QVERIFY(textEditor()->viewport()->rect().contains(textEditor()->cursorRect()));
    QCOMPARE(textEditor()->toPlainText(), "一二          ");
    QVERIFY(textEditor()->width() > 80);
}

void CaptureTest::textCanBeSelectedAndEditedAgain()
{
    const QImage blank = exported();
    clickAndType({200, 150}, "可以修改");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage typed = exported();
    const QPoint onText = changedArea(blank, typed).center();
    closeTool();

    // 没有选工具时点一下选中，拖动移动，都不会进入编辑。
    drag(m_overlay, onText, onText + QPoint(60, 40));
    QVERIFY(!textEditor());
    QCOMPARE(changedArea(blank, exported()), changedArea(blank, typed).translated(60, 40));
    drag(m_overlay, onText + QPoint(60, 40), onText);
    QCOMPARE(exported(), typed);

    // 选中后再点一下进入编辑，手抖一点也算点击，文字不会跟着挪。
    drag(m_overlay, onText, onText + QPoint(2, 1));
    QVERIFY(textEditor());
    QCOMPARE(exported(), typed);
    QTest::keyClick(textEditor(), Qt::Key_End, Qt::ControlModifier);
    typeText("了");
    QVERIFY(changedArea(blank, exported()).width() > changedArea(blank, typed).width());
    // 编辑时按住框的边拖动，整个框移动，接着还能输入。
    const QRect editor(textEditor()->mapTo(m_overlay, QPoint()), textEditor()->size());
    const QPoint edge(editor.left() + editor.width() / 4, editor.top() - 5);
    const QRect before = changedArea(blank, exported());
    drag(m_overlay, edge, edge + QPoint(30, 20));
    QCOMPARE(changedArea(blank, exported()), before.translated(30, 20));
    QVERIFY(textEditor() && textEditor()->hasFocus());
    QCOMPARE(textEditor()->mapTo(m_overlay, QPoint()), editor.topLeft() + QPoint(30, 20));
    // 只是点一下框的边也不影响输入。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, edge + QPoint(30, 20));
    QVERIFY(textEditor() && textEditor()->hasFocus());

    // 没选工具时，在空白处点一下只结束编辑，选区还在。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {40, 500});
    QVERIFY(!textEditor());
    QVERIFY(m_overlay->hasSelection());
    QCOMPARE(changedArea(blank, exported()), before.translated(30, 20));

    // 再次编辑时光标还是文字的颜色，选中的文字透过底色看得清。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, onText + QPoint(30, 20));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, onText + QPoint(30, 20));
    QVERIFY(textEditor());
    const QImage image = exported();
    const QList<QPoint> glyphs = changedPixels(blank, image);
    const auto solid = std::ranges::find_if(glyphs, [&](const QPoint &pixel) {
        const auto color = ui::fromSRgb(QColorSpace::DisplayP3).map(ui::kPrimaryColor);
        return sameColor(image.pixelColor(pixel), color);
    });
    QVERIFY(solid != glyphs.end());
    const QPoint onGlyph = *solid + kSelection.topLeft() * kScale;
    const QPoint beside = QPoint(onGlyph.x(), textEditor()->mapTo(m_overlay, QPoint(0, 1)).y() * kScale);
    QTest::keySequence(textEditor(), QKeySequence::SelectAll);
    const QImage highlighted = shown();
    QVERIFY(highlighted.pixelColor(beside) != QColor(Qt::white));
    QVERIFY2(highlighted.pixelColor(beside).green() - highlighted.pixelColor(onGlyph).green() > 60,
             qPrintable(highlighted.pixelColor(beside).name() + highlighted.pixelColor(onGlyph).name()));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {40, 500});

    // 双击直接进入编辑，不会复制截图。
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    doubleClick(m_overlay, onText + QPoint(30, 20));
    QVERIFY(textEditor());
    QCOMPARE(finished.count(), 0);
}

void CaptureTest::clickAfterTextOnlyDeselects()
{
    const QImage blank = exported();
    clickAndType({200, 150}, "第一段");
    const QImage first = exported();
    // 点空白处结束编辑，不会冒出第二个输入框。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QVERIFY(!textEditor());
    QCOMPARE(exported(), first);
    // 再点一下才放下一段。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QVERIFY(textEditor());
    typeText("第二段");
    const QImage second = exported();
    // 正在编辑时可以直接拖出下一个框。
    drag(m_overlay, {150, 200}, {350, 260});
    QVERIFY(textEditor());
    QCOMPARE(exported(), second);
    typeText("第三段");
    QVERIFY(exported() != second);

    // 点另一段文字，选中它，三段都还在。
    const QImage all = exported();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, changedArea(blank, first).center());
    QVERIFY(!textEditor());
    QCOMPARE(exported(), all);
    // 直接点进第三段时先选中，再点才编辑。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {180, 218});
    QVERIFY(!textEditor());
}

void CaptureTest::blankTextIsDiscarded()
{
    clickAndType({200, 150}, "  ");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    // 没有内容的框不留下看不见的标注。
    closeTool();
    const QImage untouched = shown();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {205, 150});
    QCOMPARE(shown(), untouched);

    // 换工具时也一样，有内容的留下。
    const QImage blank = exported();
    clickAndType({200, 150}, "留下");
    const QImage typed = exported();
    QVERIFY(typed != blank);
    QVERIFY(openTool(toolSpec(Tool::Line)));
    QVERIFY(!textEditor());
    QCOMPARE(exported(), typed);
}

void CaptureTest::textBoxCanBeResized()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Text)));
    drag(m_overlay, {200, 120}, {500, 220});
    typeText(kLongText);
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage wide = exported();
    const QRect wideArea = changedArea(blank, wide);

    // 四角和四边都有手柄，没有旋转。
    const QList<std::pair<QPoint, Qt::CursorShape>> cursors{
        {{200, 120}, Qt::SizeFDiagCursor}, {{500, 120}, Qt::SizeBDiagCursor}, {{350, 120}, Qt::SizeVerCursor},
        {{500, 170}, Qt::SizeHorCursor},   {{500, 220}, Qt::SizeFDiagCursor}, {{192, 112}, Qt::IBeamCursor},
    };
    for (const auto &[pos, shape] : cursors) {
        hover(m_overlay, pos);
        QCOMPARE(m_overlay->cursor().shape(), shape);
    }

    // 框的高度随内容变，左右两边的手柄在边的正中，先找到它再拖。
    const auto dragSide = [&](int from, int to) {
        QPoint handle(from, 130);
        for (hover(m_overlay, handle); m_overlay->cursor().shape() != Qt::SizeHorCursor; hover(m_overlay, handle))
            QVERIFY(++handle.ry() < kSelection.bottom());
        drag(m_overlay, handle, {to, handle.y()});
    };
    // 拖右边改变换行的宽度，拖回来恢复原样。
    dragSide(500, 360);
    const QRect narrow = changedArea(blank, exported());
    QVERIFY(narrow.right() < 360 && narrow.height() > wideArea.height());
    dragSide(360, 500);
    QCOMPARE(exported(), wide);
    // 拖左边时右边不动，拖过头时停在一个字的宽度。
    dragSide(200, 260);
    QVERIFY(changedArea(blank, exported()).left() >= 260);
    dragSide(260, 200);
    QCOMPARE(exported(), wide);
    dragSide(500, 100);
    QVERIFY(changedArea(blank, exported()).left() >= 200);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 拖上边把框拉高，文字跟着框的上边走；拉不到比文字还矮。
    drag(m_overlay, {200, 200}, {400, 260});
    typeText("一行");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QRect line = changedArea(blank, exported());
    drag(m_overlay, {300, 200}, {300, 160});
    QCOMPARE(changedArea(blank, exported()), line.translated(0, -40));
    drag(m_overlay, {300, 160}, {300, 400});
    const QRect lowest = changedArea(blank, exported());
    QVERIFY(lowest.bottom() < 260 && lowest.top() > line.top());
    drag(m_overlay, {400, 260}, {450, 300});
    QCOMPARE(changedArea(blank, exported()), lowest);
}

void CaptureTest::textKeepsEditingWhileStyleChanges()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    clickAndType({200, 200}, "字号");
    const QRect small = changedArea(blank, exported());
    // 拖滑块、滚滚轮、换颜色和样式以后，键盘仍然属于正在输入的文字。
    auto *slider = propertyBar()->findChild<QSlider *>();
    QTest::mouseClick(slider, Qt::LeftButton, {}, slider->rect().center());
    QVERIFY(textEditor()->hasFocus());
    slider->setValue(40);
    const QRect large = changedArea(blank, exported());
    QVERIFY(large.width() > small.width() * 3 / 2 && large.height() > small.height() * 3 / 2);
    QTest::wheelEvent(m_overlay->windowHandle(), textEditor()->mapTo(m_overlay, QPoint(20, 20)),
                      {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(slider->value(), 41);
    QVERIFY(textEditor()->hasFocus());
    QTest::mouseClick(colorButtons()[3], Qt::LeftButton);
    QVERIFY(sameColor(mainColor(exported(), changedPixels(blank, exported())), ui::kBlue)
            || sameColor(mainColor(exported(), changedPixels(blank, exported())), Qt::white));
    const QImage outlined = exported();
    QTest::mouseClick(variantButtons()[1], Qt::LeftButton);
    QVERIFY(changedArea(blank, exported()).width() < changedArea(blank, outlined).width());
    QVERIFY(sameColor(mainColor(exported(), changedPixels(blank, exported())), ui::kBlue));
    const QImage before = exported();
    typeText("继续");
    QVERIFY(exported() != before);

    // 放大到右边放不下时，文字在选区里换行。
    typeText(kLongText);
    slider->setValue(annotation::kMaxFontSize);
    QVERIFY(changedArea(blank, exported()).right() < kSelection.right());
}

QWidget *CaptureTest::outlineMenu() const
{
    auto *menu = m_overlay->findChild<QWidget *>("outlineMenu");
    return menu && menu->isVisible() ? menu : nullptr;
}

void CaptureTest::pointAt(const QWidget *widget) const
{
    QCursor::setPos(widget->mapToGlobal(widget->rect().center()));
    QCoreApplication::processEvents();
}

void CaptureTest::outlineMenuOpensOnHover()
{
    QVERIFY(openTool(toolSpec(Tool::Text)));
    // 默认不展开，鼠标停在描边的图标上才展开，停在别的地方不会。
    pointAt(variantButtons()[1]);
    QVERIFY(!outlineMenu());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    // 在二级菜单下面，和二级菜单左边对齐，大小正好放下内容。
    QCOMPARE(outlineMenu()->x(), propertyBar()->x());
    QVERIFY(outlineMenu()->y() > propertyBar()->geometry().bottom());
    QCOMPARE(outlineMenu()->size(), outlineMenu()->sizeHint());

    // 穿过中间的空隙移到三级菜单上，菜单还在，点它的空白处、滚动滚轮都不影响截图。
    const QImage blank = exported();
    pointAt(outlineMenu());
    QTest::qWait(500);
    QVERIFY(outlineMenu());
    const int fontSize = propertyBar()->findChild<QSlider *>()->value();
    QTest::mouseClick(outlineMenu(), Qt::LeftButton, {}, {3, 3});
    QTest::wheelEvent(m_overlay->windowHandle(), outlineMenu()->mapTo(m_overlay, QPoint(3, 3)),
                      {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(exported(), blank);
    QVERIFY(!textEditor());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), fontSize);
    // 移开以后收起。
    pointAt(toolbar());
    QVERIFY(QTest::qWaitFor([&] { return !outlineMenu(); }));

    // 展开时换工具或收起工具，菜单一起收起。
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    QVERIFY(openTool(toolSpec(Tool::Highlighter)));
    QVERIFY(!outlineMenu());
    QVERIFY(openTool(toolSpec(Tool::Text)));
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    closeTool();
    QVERIFY(!outlineMenu());

    // 下面放不下时在二级菜单上面展开，左右也不超出屏幕。
    for (const QRect &selection : {QRect(5, 100, 300, 400), QRect(1, 1, 798, 598)}) {
        open({plainFrame()});
        drag(m_overlay, selection.topLeft(), selection.bottomRight());
        QVERIFY(openTool(toolSpec(Tool::Text)));
        pointAt(toolbar());
        pointAt(variantButtons()[0]);
        QVERIFY(outlineMenu());
        QVERIFY(m_overlay->rect().contains(outlineMenu()->geometry()));
        QVERIFY(outlineMenu()->geometry().bottom() < propertyBar()->y());
        QCOMPARE(outlineMenu()->x(), propertyBar()->x());
    }
}

void CaptureTest::outlineMenuStaysWhileInUse()
{
    QVERIFY(openTool(toolSpec(Tool::Text)));
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    // 拖滑块时鼠标离开了菜单，松开之前不收起。
    auto *slider = outlineMenu()->findChild<QSlider *>();
    QWindow *window = m_overlay->windowHandle();
    pointAt(slider);
    QTest::mousePress(window, Qt::LeftButton, {}, slider->mapTo(m_overlay, slider->rect().center()));
    const QPoint away(700, 560);
    QCursor::setPos(m_overlay->mapToGlobal(away));
    QTest::qWait(800);
    QVERIFY(outlineMenu());
    QTest::mouseRelease(window, Qt::LeftButton, {}, away);
    QVERIFY(QTest::qWaitFor([&] { return !outlineMenu(); }));

    // 选自定义颜色时鼠标在选色面板上，三级菜单也留着，关掉面板后才收起。
    pointAt(variantButtons()[0]);
    pointAt(outlineMenu());
    QWidget *picker = openColorPicker(outlineMenu());
    QVERIFY(picker);
    QCursor::setPos(m_overlay->mapToGlobal(away));
    QTest::qWait(800);
    QVERIFY(outlineMenu());
    picker->close();
    QVERIFY(QTest::qWaitFor([&] { return !outlineMenu(); }));
}

void CaptureTest::outlineCanBeChanged()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    clickAndType({200, 200}, "描边");
    const auto has = [&](const QColor &color) {
        const QImage image = exported();
        const QColor shown = ui::fromSRgb(QColorSpace::DisplayP3).map(color);
        return std::ranges::any_of(changedPixels(blank, image),
                                   [&](const QPoint &pixel) { return sameColor(image.pixelColor(pixel), shown); });
    };
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    auto *slider = outlineMenu()->findChild<QSlider *>();
    const QList<QAbstractButton *> colors = colorButtons(outlineMenu());

    // 默认是 2 像素的白色。
    QCOMPARE(slider->value(), 2);
    QCOMPARE(colors.first()->toolTip(), "#ffffff");
    QVERIFY(has(Qt::white));
    const QRect two = changedArea(blank, exported());
    // 粗细按像素计算，四周各多出这么多，和字号无关。调的时候键盘仍然属于正在输入的文字。
    QTest::mouseClick(slider, Qt::LeftButton, {}, slider->rect().center());
    QVERIFY(textEditor()->hasFocus());
    slider->setValue(5);
    QCOMPARE(changedArea(blank, exported()), two.adjusted(-3, -3, 3, 3));

    // 换描边的颜色，文字的颜色不变；换文字的颜色，描边不变。
    QTest::mouseClick(colors[1], Qt::LeftButton);
    QVERIFY(has(Qt::black) && !has(Qt::white) && has(ui::kPrimaryColor));
    QTest::mouseClick(colorButtons()[4], Qt::LeftButton);
    QVERIFY(has(Qt::black) && has(Qt::white));
    QTest::mouseClick(colors[0], Qt::LeftButton);
    QVERIFY(has(Qt::white) && !has(Qt::black));
    QTest::mouseClick(colors[1], Qt::LeftButton);

    // 选了无描边时调描边的参数，描边跟着打开。
    QTest::mouseClick(variantButtons()[1], Qt::LeftButton);
    QVERIFY(!has(Qt::black));
    slider->setValue(3);
    QVERIFY(variantButtons()[0]->isChecked());
    QVERIFY(has(Qt::black));

    // 下次截图沿用。
    openWithSelection(grayFrame());
    clickAndType({200, 200}, "描边");
    QVERIFY(has(Qt::black));
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    slider = outlineMenu()->findChild<QSlider *>();
    QCOMPARE(slider->value(), 3);

    // 文字贴着选区的边时，最粗的描边也完整地在选区里。
    openWithSelection(grayFrame());
    clickAndType({kSelection.x() - 50, 200}, "描边");
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    slider = outlineMenu()->findChild<QSlider *>();
    slider->setValue(slider->maximum());
    const QRect thick = changedArea(blank, exported());
    QVERIFY(thick.left() > kSelection.left() && thick.left() < kSelection.left() + 10);
}

void CaptureTest::typeKeys(const QString &text) const
{
    for (const QChar character : text)
        QTest::keyClick(m_overlay->windowHandle(), character.toLatin1());
}

QListWidget *CaptureTest::fontList() const
{
    auto *list = m_overlay->findChild<QListWidget *>();
    return list && list->isVisible() ? list : nullptr;
}

void CaptureTest::fontCanBeChosen()
{
    const QImage blank = exported();
    clickAndType({200, 200}, "Font");
    const QImage standard = exported();
    QWindow *window = m_overlay->windowHandle();
    QCOMPARE(fontBox()->text(), "系统默认");
    QVERIFY(!fontList());

    // 点开后列出全部字体，标出现在用的，直接输入就开始筛选。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QVERIFY(fontList());
    const int all = fontList()->count();
    // 第一行是系统默认。私有字体是系统界面自己用的，不列出来。
    QCOMPARE(all, 1 + std::ranges::count_if(QFontDatabase::families(), std::not_fn(&QFontDatabase::isPrivateFamily)));
    QCOMPARE(fontList()->currentRow(), 0);
    const QString family("Courier New");
    typeKeys("courier n");
    QVERIFY(fontList()->count() < all);
    QCOMPARE(fontList()->currentItem()->text(), family);
    QCOMPARE(exported(), standard);
    QTest::keyClick(window, Qt::Key_Return);
    QVERIFY(!fontList());
    QCOMPARE(fontBox()->text(), family);
    const QImage courier = exported();
    QVERIFY(courier != standard && courier != blank);
    // 筛选时打的字没有进到标注里，选完字体接着输入。滚轮调的是字号，不会换字体。
    QCOMPARE(textEditor()->toPlainText(), "Font");
    QVERIFY(textEditor()->hasFocus());
    const int size = propertyBar()->findChild<QSlider *>()->value();
    QTest::wheelEvent(window, fontBox()->mapTo(m_overlay, fontBox()->rect().center()),
                      {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(fontBox()->text(), family);
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), size + 1);
    propertyBar()->findChild<QSlider *>()->setValue(size);

    // 也可以用方向键移动，或者用鼠标点。再点开时标出的是现在的字体。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QCOMPARE(fontList()->currentItem()->text(), family);
    QVERIFY(fontList()->viewport()->rect().contains(fontList()->visualItemRect(fontList()->currentItem())));
    const int row = fontList()->currentRow();
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(fontList()->currentRow(), row + 1);
    QTest::keyClick(window, Qt::Key_Up);
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(fontList()->currentRow(), row - 1);
    const QString other = fontList()->currentItem()->text();
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(fontBox()->text(), other);
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    typeKeys(family);
    QTest::mouseClick(fontList()->viewport(), Qt::LeftButton, {},
                      fontList()->visualItemRect(fontList()->item(0)).center());
    QVERIFY(!fontList());
    QCOMPARE(fontBox()->text(), family);
    QCOMPARE(exported(), courier);

    // 下次截图沿用。
    openWithSelection();
    clickAndType({200, 200}, "Font");
    QCOMPARE(fontBox()->text(), family);
    QCOMPARE(changedArea(blank, exported()).size(), changedArea(blank, courier).size());
    // 可以换回系统默认。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Backspace);
    QCOMPARE(fontList()->count(), all);
    QCOMPARE(fontList()->currentRow(), 0);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Return);
    QCOMPARE(fontBox()->text(), "系统默认");
    // 框是按原来字体的高度摆放的，位置可以差一点。
    const auto cropped = [&](const QImage &image) {
        const QRect area = changedArea(blank, image).translated(-kSelection.topLeft());
        return image.copy(QRect(area.topLeft() * kScale, area.size() * kScale));
    };
    QCOMPARE(cropped(exported()), cropped(standard));
    // 设置里的字体没有安装时用默认的。
    QSettings settings;
    settings.setValue("annotation/text/fontFamily", "No Such Font");
    settings.sync();
    openWithSelection();
    clickAndType({200, 200}, "Font");
    QCOMPARE(exported(), standard);
}

void CaptureTest::fontSearchIsFuzzy_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<QString>("best");
    const qsizetype space = kTwoWordFont.indexOf(' ');
    QTest::newRow("开头，不分大小写") << kLatinFont.first(4).toUpper() << kLatinFont;
    QTest::newRow("开头的排在前面") << "times" << "Times New Roman";
    QTest::newRow("单词的开头") << "roman" << "Times New Roman";
    QTest::newRow("单词的中间") << kTwoWordFont.sliced(1, space + 1).toLower() << kTwoWordFont;
    QTest::newRow("漏掉空格") << "timesnewroman" << "Times New Roman";
    QTest::newRow("只打几个字母") << (kTwoWordFont.first(3) + kTwoWordFont.sliced(space + 1, 3)).toLower()
                                  << kTwoWordFont;
    QTest::newRow("多打空格") << "cour  new" << "Courier New";
}

void CaptureTest::fontSearchIsFuzzy()
{
    QFETCH(QString, query);
    QFETCH(QString, best);
    QVERIFY(openTool(toolSpec(Tool::Text)));
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    typeKeys(query);
    QCOMPARE(fontList()->currentRow(), 0);
    QCOMPARE(fontList()->currentItem()->text(), best);
}

void CaptureTest::fontsHaveChineseNames()
{
    const QImage blank = exported();
    clickAndType({200, 200}, "字体");
    const QImage standard = exported();
    // 一种字体只占一行。有中文名的显示中文名，右边是英文名；其他的只显示英文名。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    const auto rows = [&](const QString &name) { return fontList()->findItems(name, Qt::MatchExactly); };
    const auto hasTextOnRight = [&](const QString &name) {
        fontList()->scrollToItem(rows(name).first());
        const QRect row = fontList()->visualItemRect(rows(name).first());
        const QImage image = fontList()->viewport()->grab(row.adjusted(row.width() * 3 / 5, 0, -6, 0)).toImage();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixel(x, y) != image.pixel(0, 0))
                    return true;
            }
        }
        return false;
    };
    QCOMPARE(rows(kSongName).size(), 1);
    QVERIFY(rows(kSongFont).isEmpty());
    QVERIFY(hasTextOnRight(kSongName));
    for (const QString &name : {QString("Courier New"), kLatinFont}) {
        QCOMPARE(rows(name).size(), 1);
        QVERIFY(!hasTextOnRight(name));
    }

    // 中文名和英文名都能搜到同一行，中文用输入法输入。
    typeKeys(kSongFont.section(' ', 0, 0).toLower());
    QCOMPARE(fontList()->item(0)->text(), kSongName);
    QCOMPARE(fontList()->item(1)->text(), kOtherSongName);
    fontBox()->selectAll();
    typeText(kOtherSongName.first(1) + kOtherSongName.last(1));
    QCOMPARE(fontList()->count(), 1);
    fontBox()->selectAll();
    typeText("宋体");
    QCOMPARE(fontList()->count(), 2);
    QCOMPARE(fontList()->currentItem()->text(), kSongName);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Return);
    QCOMPARE(fontBox()->text(), kSongName);
    const QImage songti = exported();
    QVERIFY(songti != standard && songti != blank);

    // 下次截图沿用，再点开时标出的是它。
    openWithSelection();
    clickAndType({200, 200}, "字体");
    QCOMPARE(fontBox()->text(), kSongName);
    QCOMPARE(changedArea(blank, exported()).size(), changedArea(blank, songti).size());
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QCOMPARE(fontList()->currentItem()->text(), kSongName);
}

void CaptureTest::fontListClosesWithoutChange()
{
    clickAndType({200, 200}, "Font");
    const QImage before = exported();
    QWindow *window = m_overlay->windowHandle();
    const auto openAndType = [&](const QString &query) {
        QTest::mouseClick(fontBox(), Qt::LeftButton);
        typeKeys(query);
    };
    const auto unchanged = [&] {
        return !fontList() && fontBox()->text() == "系统默认" && textEditor() && textEditor()->hasFocus()
            && exported() == before;
    };
    // 没有匹配的字体时给出提示，回车和点这行提示都不起作用。
    openAndType("zzqqzz");
    QCOMPARE(fontList()->count(), 1);
    QCOMPARE(fontList()->item(0)->text(), "没有匹配的字体");
    QTest::keyClick(window, Qt::Key_Return);
    QTest::mouseClick(fontList()->viewport(), Qt::LeftButton, {},
                      fontList()->visualItemRect(fontList()->item(0)).center());
    QVERIFY(fontList());
    // Esc 只收起列表，不结束编辑，也不退出截图。
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(unchanged());

    // 展开列表时三级菜单立即收起，之后鼠标经过描边的图标也不展开，两个菜单不会叠在一起。
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    openAndType("cour");
    QVERIFY(!outlineMenu());
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(!outlineMenu());
    // 在列表里滚动到头以后，也不会改字号。
    const int size = propertyBar()->findChild<QSlider *>()->value();
    for (int i = 0; i < 3; ++i) {
        QTest::wheelEvent(window, fontList()->mapTo(m_overlay, fontList()->rect().center()),
                          {0, QWheelEvent::DefaultDeltasPerStep});
    }
    QVERIFY(fontList());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), size);
    // 点二级菜单的空白处、点正在编辑的文字，都收起列表，接着输入。
    QTest::mouseClick(propertyBar(), Qt::LeftButton, {}, {1, 1});
    QVERIFY(unchanged());
    openAndType("cour");
    QTest::mouseClick(textEditor()->viewport(), Qt::LeftButton, {}, {5, 5});
    QVERIFY(unchanged());
    // 点右边的箭头展开，再点一次收起。
    auto *arrow = fontBox()->findChild<QToolButton *>();
    QTest::mouseClick(arrow, Qt::LeftButton);
    QVERIFY(fontList());
    QTest::mouseClick(arrow, Qt::LeftButton);
    QVERIFY(unchanged());
    // 用滚轮改字号时也收起。
    openAndType("cour");
    QTest::wheelEvent(window, {200, 300}, {0, QWheelEvent::DefaultDeltasPerStep});
    QVERIFY(!fontList());
    QVERIFY(textEditor()->hasFocus());

    // 没有在编辑文字时，收起后按键回到截图窗口。换工具时列表一起收起。
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(!textEditor());
    openAndType("cour");
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(!fontList() && !m_overlay->focusWidget());
    openAndType("cour");
    QVERIFY(openTool(toolSpec(Tool::Highlighter)));
    QVERIFY(!fontList() && !m_overlay->focusWidget());
}

void CaptureTest::fontListFitsOnScreen()
{
    // 下面放得下时在二级菜单下面展开，放不下时在上面。左边都和字体框对齐。
    for (const auto &[selection, below] :
         {std::pair(QRect(100, 50, 600, 150), true), std::pair(QRect(100, 100, 600, 400), false)}) {
        open({plainFrame()});
        drag(m_overlay, selection.topLeft(), selection.bottomRight());
        QVERIFY(openTool(toolSpec(Tool::Text)));
        QTest::mouseClick(fontBox(), Qt::LeftButton);
        const auto check = [&, below = below] {
            const QRect list = fontList()->geometry();
            QCOMPARE(list.x(), fontBox()->mapTo(m_overlay, QPoint()).x());
            QVERIFY(m_overlay->rect().contains(list));
            const int gap = below ? list.top() - propertyBar()->geometry().bottom()
                                  : propertyBar()->geometry().top() - list.bottom();
            QCOMPARE(gap, 5);
        };
        check();
        const int height = fontList()->height();
        QVERIFY(height < 260);
        // 露出来的都是完整的行。
        QCOMPARE(fontList()->visualItemRect(fontList()->item(7)).bottom(), fontList()->viewport()->rect().bottom());
        // 匹配的字体少时列表跟着变矮，仍然贴着二级菜单。
        typeKeys("timesnewroman");
        QVERIFY(fontList()->height() < height);
        check();
    }
}

void CaptureTest::textKeysStayInEditor()
{
    clickAndType({200, 200}, "abc");
    QTextEdit *editor = textEditor();
    // 编辑时的按键属于输入框。
    QTest::keyClick(editor, Qt::Key_Backspace);
    QCOMPARE(editor->toPlainText(), "ab");
    QTest::keySequence(editor, QKeySequence::Undo);
    QCOMPARE(editor->toPlainText(), "abc");
    // 选了一段文字时 ⌘C 复制这段文字，粘贴只要文字，不带格式。
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keySequence(editor, QKeySequence::SelectAll);
    QTest::keySequence(editor, QKeySequence::Copy);
    QCOMPARE(finished.count(), 0);
    QCOMPARE(QGuiApplication::clipboard()->text(), "abc");
    QTest::keyClick(editor, Qt::Key_Right);
    const QImage image = exported();
    auto *rich = new QMimeData;
    rich->setHtml("<b style='font-size:60px'>X</b>");
    rich->setText("X");
    QGuiApplication::clipboard()->setMimeData(rich);
    QTest::keySequence(editor, QKeySequence::Paste);
    QCOMPARE(editor->toPlainText(), "abcX");
    QTest::keyClick(editor, Qt::Key_Backspace);
    QCOMPARE(exported(), image);
    // 没有选文字时 ⌘C 复制截图，正在输入的文字也在里面。
    QTest::keySequence(editor, QKeySequence::Copy);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
}

void CaptureTest::composingTextIsShown()
{
    const QImage blank = exported();
    clickAndType({200, 200}, {});
    const auto compose = [&](const QString &text) {
        QTextCharFormat format;
        format.setFontUnderline(true);
        QInputMethodEvent event(text,
                                {{QInputMethodEvent::TextFormat, 0, int(text.size()), format},
                                 {QInputMethodEvent::Cursor, int(text.size()), 1, {}}});
        QApplication::sendEvent(QApplication::focusWidget(), &event);
    };
    // 还没上屏的拼音跟着显示，框随它变宽，下面有横线。
    compose("ni");
    const QRect two = changedArea(blank, exported());
    const QImage plain = shown();
    compose("ni hao ya zai zhe li");
    QVERIFY(changedArea(blank, exported()).width() > two.width() * 3);
    QVERIFY(shown() != plain);
    QVERIFY(textEditor()->width() >= changedArea(blank, exported()).width() - 4);
    // 候选框跟着光标走。
    const QRect caret = textEditor()->inputMethodQuery(Qt::ImCursorRectangle).toRect();
    QVERIFY(caret.x() > two.width());
    compose({});
    QCOMPARE(exported(), blank);
    typeText("你好");
    QCOMPARE(textEditor()->toPlainText(), "你好");
}

void CaptureTest::textEditingEndsWithSelection()
{
    // 在另一块屏幕上框选，不会清除正在编辑的文字。
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.bottomRight());
    clickAndType({200, 200}, "保留");
    closeTool();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {210, 200});
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {210, 200});
    QVERIFY(textEditor());
    drag(secondOverlay(), {100, 80}, {400, 300});
    QCOMPARE(textEditor()->toPlainText(), "保留");
    QVERIFY(m_overlay->hasSelection());

    // 正在编辑时关闭截图界面。
    openWithSelection();
    clickAndType({200, 200}, "关闭");
    m_session.reset();
}

CaptureOverlay *CaptureTest::secondOverlay() const
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *overlay = qobject_cast<CaptureOverlay *>(window); overlay && overlay != m_overlay)
            return overlay;
    }
    return nullptr;
}

// 序号的样式在二级菜单里的位置。
constexpr int kFilledNumber = 0;
constexpr int kOutlinedNumber = 2;
constexpr int kPlainNumber = 3;

void CaptureTest::typeNextNumber(const QString &number)
{
    QTest::mouseClick(nextNumberInput(), Qt::LeftButton);
    QTest::keyClicks(nextNumberInput(), number);
    QTest::keyClick(nextNumberInput(), Qt::Key_Return);
    QCOMPARE(nextNumberInput()->text(), number);
}

void CaptureTest::chooseNumbering(const QString &text)
{
    QTest::mouseClick(numberingButton(), Qt::LeftButton);
    QMenu *menu = numberingButton()->menu();
    QVERIFY(QTest::qWaitFor([&] { return menu->isVisible(); }));
    const QList<QAction *> actions = menu->actions();
    const auto action = std::ranges::find(actions, text, &QAction::text);
    QVERIFY2(action != actions.end(), qPrintable(text));
    menu->setActiveAction(*action);
    QTest::keyClick(menu, Qt::Key_Return);
    m_view->activateWindow();
    QCOMPARE(numberingButton()->text(), text);
}

QImage CaptureTest::numbersPlacedAt(const QList<std::pair<QString, QPoint>> &numbers)
{
    openWithSelection();
    if (!openTool(toolSpec(Tool::Number)))
        return {};
    for (const auto &[number, pos] : numbers) {
        typeNextNumber(number);
        clickView(pos);
    }
    return exported();
}

QString CaptureTest::recognizedText()
{
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(toolbar(), "OCR 提取文字");
    // 没有识别到时会弹出警告，关掉它才能继续。
    QTimer closeWarning;
    connect(&closeWarning, &QTimer::timeout, this, [] {
        if (QWidget *warning = QApplication::activeModalWidget())
            warning->close();
    });
    closeWarning.start(100);
    return finished.wait() ? QGuiApplication::clipboard()->text() : QString();
}

// 点一下放一个，数字自动加 1。
void CaptureTest::numbersCountUp()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(40);
    QCOMPARE(nextNumberInput()->text(), "1");
    for (int i = 0; i < 4; ++i) {
        const QPoint pos(160 + i * 100, 200);
        const QImage before = exported();
        // 按下时就显示，松开之前跟着鼠标移动。
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, pos - QPoint(0, 60));
        QVERIFY(exported() != before);
        QTest::mouseMove(m_overlay, pos);
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, pos);
        QCOMPARE(nextNumberInput()->text(), QString::number(i + 2));
        // 数字的正中在点的地方。
        const QPoint center = changedArea(before, exported()).center();
        QVERIFY((center - pos).manhattanLength() <= 2);
    }
    QVERIFY(exported() != blank);
    // 点已有的序号是选中它，不会放新的。
    clickView({260, 200});
    QCOMPARE(nextNumberInput()->text(), "5");
    QCOMPARE(recognizedText(), "1 2 3 4");
}

// 中途可以改成别的数字，之后从它开始加。只对这次截图有效，下次又从 1 开始。
void CaptureTest::numbersCanStartAnywhere()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(40);
    typeNextNumber("0");
    clickView({140, 200});
    clickView({220, 200});
    clickView({300, 200});
    QCOMPARE(nextNumberInput()->text(), "3");
    // 刚放下的序号还选中着，改的只是下一个。
    const QImage placed = exported();
    typeNextNumber("10");
    QCOMPARE(difference(exported(), placed), "");
    clickView({400, 200});
    clickView({520, 200});
    QCOMPARE(nextNumberInput()->text(), "12");
    // 收起工具再打开，接着往下数。
    closeTool();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "12");
    QCOMPARE(recognizedText(), "0 1 2 10 11");

    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");
    // 样式和大小仍然沿用上次的。
    QVERIFY(variantButtons()[kPlainNumber]->isChecked());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 40);
}

void CaptureTest::numberInputKeepsKeysToItself()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({200, 200});
    const QImage placed = exported();
    QTest::mouseClick(nextNumberInput(), Qt::LeftButton);
    QTest::keyClicks(nextNumberInput(), "25");
    // delete 删的是数字，删空时下一个保持不变。
    QTest::keyClick(nextNumberInput(), Qt::Key_Backspace);
    QTest::keyClick(nextNumberInput(), Qt::Key_Backspace);
    QCOMPARE(difference(exported(), placed), "");
    // 不按回车，直接点截图也生效。
    clickView({300, 200});
    QVERIFY(!nextNumberInput()->hasFocus());
    QCOMPARE(nextNumberInput()->text(), "3");
    QCOMPARE(difference(exported(), numbersPlacedAt({{"1", {200, 200}}, {"2", {300, 200}}})), "");
}

void CaptureTest::numberingCanBeChosen_data()
{
    QTest::addColumn<QString>("numbering");
    QTest::addColumn<QStringList>("starts");
    QTest::addColumn<QString>("expected");
    QTest::newRow("阿拉伯数字") << "1.2.3" << QStringList{"9", "10", "128"} << "9 10 128";
    QTest::newRow("罗马数字") << "I.II.III" << QStringList{"4", "28", "49"} << "IV XXVIII XLIX";
    // 26 个字母用完以后接着是两个字母的。罗马数字和字母没有 0，仍然写成 0。
    QTest::newRow("小写字母") << "a.b.c" << QStringList{"2", "52", "28"} << "b az ab";
    QTest::newRow("大写字母") << "A.B.C" << QStringList{"0", "2", "28"} << "0 B AB";
    QTest::newRow("汉字，两位以内") << "一.二.三" << QStringList{"0", "10", "12", "20"} << "零 十 十二 二十";
    QTest::newRow("汉字，三位") << "一.二.三" << QStringList{"101", "110", "234"} << "一百零一 一百一十 二百三十四";
}

void CaptureTest::numberingCanBeChosen()
{
    QFETCH(QString, numbering);
    QFETCH(QStringList, starts);
    QFETCH(QString, expected);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(numberingButton()->text(), "1.2.3");
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(32);
    chooseNumbering(numbering);
    for (int i = 0; i < starts.size(); ++i) {
        typeNextNumber(starts[i]);
        clickView({180 + i * 340 / int(starts.size() - 1), 200});
    }
    // 识别结果里，同一行的几个数字之间有没有空格取决于离得多远。
    QCOMPARE(recognizedText().remove(' '), expected.remove(' '));

    // 类型和其他样式一样，下次截图沿用。
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(numberingButton()->text(), numbering);
    // 设置里的类型不存在时用默认的。
    QSettings settings;
    settings.setValue("annotation/number/numbering", 99);
    settings.sync();
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(numberingButton()->text(), "1.2.3");
}

// 和颜色、粗细一样，改的是选中的序号和之后放的，已经放好的其他序号不变。
void CaptureTest::numberingChangesSelectedAndLaterNumbers()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(40);
    clickView({160, 200});
    clickView({300, 200});
    QVERIFY(repaintsEverythingChangedBy([&] { chooseNumbering("A.B.C"); }));
    clickView({440, 200});
    // 点选已有的序号，二级菜单换成它的类型。
    clickView({160, 200});
    QCOMPARE(numberingButton()->text(), "1.2.3");
    QCOMPARE(recognizedText(), "1 B C");
}

// 删掉中间的序号，后面连着的往前补。中途改过开始数字时，前后各算各的。
void CaptureTest::deletedNumberIsFilledIn()
{
    const auto place = [](int i) { return QPoint(150 + i * 60, 200); };
    const auto remove = [&](int i) {
        clickView(place(i));
        QVERIFY(repaintsEverythingChangedBy([&] { QTest::keyClick(m_overlay, Qt::Key_Backspace); }));
    };
    const auto undo = [this] { QTest::keySequence(m_overlay, QKeySequence::Undo); };
    const auto redo = [this] { QTest::keySequence(m_overlay, QKeySequence::Redo); };
    QVERIFY(openTool(toolSpec(Tool::Number)));
    for (int i = 0; i < 4; ++i)
        clickView(place(i));
    const QImage four = exported();
    remove(1);
    const QImage three = exported();
    QCOMPARE(nextNumberInput()->text(), "4");
    // 补号和删除是一步，撤销后全部回到原来的数字。
    QVERIFY(repaintsEverythingChangedBy(undo));
    QCOMPARE(difference(exported(), four), "");
    QCOMPARE(nextNumberInput()->text(), "5");
    redo();
    QCOMPARE(difference(exported(), three), "");
    QCOMPARE(nextNumberInput()->text(), "4");
    // 已经准备好的开始数字不受删除影响。
    typeNextNumber("10");
    remove(3);
    QCOMPARE(nextNumberInput()->text(), "10");
    undo();
    clickView(place(4));
    clickView(place(5));
    clickView(place(6));
    remove(0);
    const QImage grouped = exported();
    QCOMPARE(nextNumberInput()->text(), "13");
    remove(4);
    const QImage tail = exported();
    QCOMPARE(nextNumberInput()->text(), "12");
    // 最后一组删光以后，仍然从它开始的数字接着放。
    remove(5);
    remove(6);
    QCOMPARE(nextNumberInput()->text(), "10");

    // 又从 1 数了一组时，删掉第一组里的，第二组不变。
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    for (int i = 0; i < 6; ++i) {
        if (i == 3)
            typeNextNumber("1");
        clickView(place(i));
    }
    remove(1);
    const QImage restarted = exported();
    QCOMPARE(nextNumberInput()->text(), "4");
    QCOMPARE(difference(restarted,
                        numbersPlacedAt(
                            {{"1", place(0)}, {"2", place(2)}, {"1", place(3)}, {"2", place(4)}, {"3", place(5)}})),
             "");

    QCOMPARE(difference(three, numbersPlacedAt({{"1", place(0)}, {"2", place(2)}, {"3", place(3)}})), "");
    QCOMPARE(difference(grouped,
                        numbersPlacedAt(
                            {{"1", place(2)}, {"2", place(3)}, {"10", place(4)}, {"11", place(5)}, {"12", place(6)}})),
             "");
    QCOMPARE(difference(tail, numbersPlacedAt({{"1", place(2)}, {"2", place(3)}, {"10", place(5)}, {"11", place(6)}})),
             "");
}

// 撤销以后，下一个数字也退回去，包括刚改过的开始数字。
void CaptureTest::undoGivesNumberBack()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({200, 200});
    clickView({260, 200});
    typeNextNumber("10");
    clickView({320, 200});
    const QImage placed = exported();
    QCOMPARE(nextNumberInput()->text(), "11");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "10");
    clickView({320, 200});
    QCOMPARE(difference(exported(), placed), "");
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "2");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "1");
    for (int i = 0; i < 3; ++i)
        clickButton(toolbar(), "重做");
    QCOMPARE(nextNumberInput()->text(), "11");
    QCOMPARE(difference(exported(), placed), "");

    // 删光以后重新框选，从看到的数字开始，之前的步骤都忘掉。
    for (int i = 0; i < 2; ++i)
        clickButton(toolbar(), "撤销");
    clickView({200, 200});
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(nextNumberInput()->text(), "1");
    typeNextNumber("7");
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {250, 200});
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, kSelection.topLeft(), kSelection.bottomRight());
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "7");
    clickView({200, 200});
    QCOMPARE(nextNumberInput()->text(), "8");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "7");
}

// 误点没有选区的屏幕，不占用数字。
void CaptureTest::numbersIgnoreOtherScreens()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({200, 200});
    QTest::mouseClick(secondOverlay(), Qt::LeftButton, {}, {300, 300});
    QCOMPARE(nextNumberInput()->text(), "2");
    clickView({300, 200});
    QCOMPARE(nextNumberInput()->text(), "3");
    // 删光以后改到那块屏幕上框选，仍然从 1 开始。
    for (int i = 0; i < 2; ++i) {
        clickView({200 + i * 100, 200});
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
    QTest::mouseClick(secondOverlay(), Qt::LeftButton, {}, {400, 400});
    closeTool();
    drag(secondOverlay(), {100, 80}, {600, 380});
    m_view = secondOverlay();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");
    QTest::mouseClick(m_view, Qt::LeftButton, {}, {200, 200});
    QCOMPARE(nextNumberInput()->text(), "2");
}

// 数字多时底色变宽，浅色的底配深色的字。
void CaptureTest::numbersStayReadable()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    propertyBar()->findChild<QSlider *>()->setValue(18);
    for (int variant = 0; variant < variantButtons().size(); ++variant) {
        variantButtons()[variant]->click();
        const auto placed = [&](const QString &number) {
            typeNextNumber(number);
            clickView({300, 200});
            const QImage image = exported();
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
            return image;
        };
        const QSize one = changedArea(blank, placed("1")).size();
        const QSize three = changedArea(blank, placed("888")).size();
        QVERIFY(three.width() > three.height() + 5);
        if (variant != kPlainNumber) {
            QCOMPARE(one.width(), one.height());
            // 空心圆形的线条占了里面的地方，两位数时就要变宽。
            if (variant != kOutlinedNumber)
                QCOMPARE(changedArea(blank, placed("88")).size(), one);
            QCOMPARE(three.height(), one.height());
        }
    }
    variantButtons()[kFilledNumber]->click();
    typeNextNumber("8");
    clickView({300, 200});
    const auto countOf = [&](const QColor &color) {
        const QImage image = exported();
        return std::ranges::count_if(changedPixels(blank, image),
                                     [&](const QPoint &pixel) { return image.pixelColor(pixel) == color; });
    };
    // 空心圆形里，几个数字都不碰到边线：从边线出发，沿着有颜色的像素走不到数字上。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    variantButtons()[kOutlinedNumber]->click();
    typeNextNumber("888");
    clickView({300, 200});
    const QImage outlined = exported();
    QSet<QPoint> inked;
    for (const QPoint &pixel : changedPixels(blank, outlined)) {
        if (outlined.pixelColor(pixel) != Qt::white)
            inked.insert(pixel);
    }
    QList<QPoint> border{*std::ranges::min_element(inked, {}, &QPoint::x)};
    inked.remove(border.first());
    while (!border.isEmpty()) {
        const QPoint pixel = border.takeLast();
        for (const QPoint &step : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
            if (inked.remove(pixel + step))
                border.append(pixel + step);
        }
    }
    QVERIFY(!inked.isEmpty());
    const auto [left, right] = std::ranges::minmax(inked, {}, &QPoint::x);
    QVERIFY(right.x() - left.x() > 28 * kScale);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    variantButtons()[kFilledNumber]->click();
    clickView({300, 200});

    // 依次是红、白、黑色的底。
    QVERIFY(countOf(Qt::white) > 50);
    QTest::mouseClick(colorButtons()[4], Qt::LeftButton);
    QVERIFY(countOf(Qt::white) > countOf(Qt::black));
    QVERIFY(countOf(Qt::black) > 50);
    QTest::mouseClick(colorButtons()[5], Qt::LeftButton);
    QVERIFY(countOf(Qt::black) > countOf(Qt::white));
    QVERIFY(countOf(Qt::white) > 50);
}

void CaptureTest::onlyOneScreenHasSelection()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    CaptureOverlay *second = secondOverlay();
    QVERIFY(second);
    drag(m_overlay, {100, 80}, {400, 300});
    QVERIFY(m_overlay->hasSelection());
    drag(second, {100, 80}, {400, 300});
    QVERIFY(second->hasSelection());
    QVERIFY(!m_overlay->hasSelection());
}

void CaptureTest::skipMotion(int time) const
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

// 预览框的边框画在范围的内侧，这里从边框里面的亮处往外算回去。
QRect CaptureTest::shownArea() const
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

namespace {

// 两个重叠的窗口，小的在上面。大的有一部分在屏幕外面。
constexpr QRect kFrontWindow(300, 200, 300, 200);
constexpr QRect kBackWindow(100, 100, 900, 400);
const QList<platform::ScreenWindow> kWindows{{kFrontWindow, 11}, {kBackWindow, 22}};
constexpr QRect kVisibleBackWindow(100, 100, 700, 400);

// 后面的窗口里的一条帖子，从里到外是正文、帖子和网页内容区。
constexpr QRect kPostText(130, 420, 150, 30);
constexpr QRect kPost(120, 410, 400, 80);
constexpr QRect kPage(110, 120, 600, 5000);
const QList<QRect> kPostElements{kPostText, kPost, kPage};
constexpr QPoint kInPost(140, 430);

void turnWheel(QWidget *widget, const QPoint &pos, int steps)
{
    QTest::wheelEvent(widget->windowHandle(), pos, {0, steps * QWheelEvent::DefaultDeltasPerStep});
}

} // namespace

void CaptureTest::windowUnderMouseIsPreviewed()
{
    open({plainFrame()}, kWindows);
    // 重叠的地方是上面的窗口。
    hover(m_overlay, {400, 300});
    QCOMPARE(brightArea(), kFrontWindow);
    hover(m_overlay, {150, 300});
    QCOMPARE(brightArea(), kVisibleBackWindow);
    // 没有窗口的地方是整块屏幕。
    hover(m_overlay, {20, 20});
    QCOMPARE(brightArea(), QRect({}, kScreenSize));
    QVERIFY(!m_overlay->hasSelection());
    QVERIFY(!toolbar()->isVisible());

    // 从大到小、从小到大，动画的每一步都要重绘变过的地方。
    for (const QPoint &pos : {QPoint(400, 300), QPoint(150, 300)}) {
        QVERIFY(repaintsEverythingChangedBy([&] {
            hover(m_overlay, pos);
            skipMotion(20);
        }));
        QVERIFY(repaintsEverythingChangedBy([&] { skipMotion(60); }));
        QVERIFY(repaintsEverythingChangedBy([&] { skipMotion(); }));
    }
}

void CaptureTest::previewShowsPositionAndSize()
{
    // 只有位置不同的两个窗口，标签上的字也不同。
    const auto label = [this](const QRect &window) {
        open({plainFrame()}, {{window, 0}});
        hover(m_overlay, window.center());
        skipMotion();
        return m_overlay->grab(QRect(window.topLeft() - QPoint(0, 28), QSize(200, 26))).toImage();
    };
    const QImage first = label({100, 100, 300, 200});
    QVERIFY(first != label({130, 100, 300, 200}));
    QVERIFY(first != label({100, 100, 330, 200}));
    QCOMPARE(first, label({100, 100, 300, 200}));

    // 边框是蓝色，在范围的内侧，铺满屏幕的窗口也看得到。
    hover(m_overlay, {700, 500});
    skipMotion();
    const QColor corner = shown().pixelColor(1, kScreenSize.height() * kScale - 2);
    QVERIFY(corner.blue() > 200 && corner.red() < 100);
}

void CaptureTest::elementUnderMouseIsPreviewed()
{
    // 一打开就会问鼠标下面的元素，那时已经在这里。
    QCursor::setPos(kInPost);
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    // 程序回答之前先显示整个窗口。
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QCOMPARE(FakeFinder::current->processId, 22);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);

    // 移到旁边的头像上。
    constexpr QRect avatar(300, 420, 40, 40);
    hover(m_overlay, avatar.center());
    FakeFinder::current->answer({avatar, kPost, kPage});
    QCOMPARE(brightArea(), avatar);
    // 认不出元素时显示整个窗口。
    hover(m_overlay, {750, 450});
    FakeFinder::current->answer({});
    QCOMPARE(brightArea(), kVisibleBackWindow);
}

void CaptureTest::previewCanBeSelected()
{
    const auto frame = gradientFrame();
    open({frame}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    // 点的时候手抖了几个像素，也是选中预览的范围。
    drag(m_overlay, kInPost, kInPost + QPoint(3, 2));
    QCOMPARE(m_overlay->selection(), kPostText);
    QVERIFY(toolbar()->isVisible());
    const QRect pixels(kPostText.topLeft() * kScale, kPostText.size() * kScale);
    QCOMPARE(difference(exported(), frame.image.copy(pixels)), "");

    // 选中以后和手动框选的一样，可以调整，也不再预览别的窗口。
    drag(m_overlay, kPostText.topLeft(), kPostText.topLeft() - QPoint(20, 10));
    const QRect adjusted = kPostText.adjusted(-20, -10, 0, 0);
    QCOMPARE(m_overlay->selection(), adjusted);
    hover(m_overlay, {400, 300});
    turnWheel(m_overlay, {400, 300}, 1);
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    QCOMPARE(m_overlay->selection(), adjusted);

    // 放弃选区以后重新预览。
    open({plainFrame()}, kWindows);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {150, 150});
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(brightArea(), kVisibleBackWindow);
    // 窗口有一部分在屏幕外面，只选中屏幕上的部分。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {150, 150});
    QCOMPARE(m_overlay->selection(), kVisibleBackWindow);
}

void CaptureTest::previewDoesNotBlockDragging()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    // 从预览框里拖到外面，得到的是拖出来的范围。
    drag(m_overlay, kInPost, {500, 550});
    QCOMPARE(m_overlay->selection(), QRect(kInPost, QPoint(499, 549)));

    // 水平拖出去又松开，没有框住任何内容，不能选中预览的窗口。
    open({plainFrame()}, kWindows);
    hover(m_overlay, {150, 150});
    drag(m_overlay, {150, 150}, {300, 150});
    QVERIFY(!m_overlay->hasSelection());

    // 按住的时候程序才回答，松开选中的仍然是按下时看到的范围。
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, kInPost);
    QCOMPARE(m_overlay->selection(), kVisibleBackWindow);
}

void CaptureTest::wheelChangesPreviewLevel()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    // 有的元素和外面一层一样大，有的不包含里面的元素（浮在外面的菜单），有的范围是空的，都不算单独的一层。
    FakeFinder::current->answer({kPostText, kPostText, {}, kPost, QRect(130, 415, 20, 20), kPage, kBackWindow});
    // 网页内容区比窗口长，只框窗口里的部分。
    constexpr QRect visiblePage(110, 120, 600, 380);
    for (const QRect &expected : {kPost, visiblePage, kVisibleBackWindow, kVisibleBackWindow}) {
        turnWheel(m_overlay, kInPost, 1);
        QCOMPARE(brightArea(), expected);
    }
    for (const QRect &expected : {visiblePage, kPost, kPostText, kPostText}) {
        turnWheel(m_overlay, kInPost, -1);
        QCOMPARE(brightArea(), expected);
    }

    // 扩大以后鼠标在这个范围里移动，预览的范围不变，移到别的地方才重新识别。
    turnWheel(m_overlay, kInPost, 1);
    constexpr QRect avatar(300, 420, 40, 40);
    hover(m_overlay, avatar.center());
    FakeFinder::current->answer({avatar, kPost, kPage});
    QCOMPARE(brightArea(), kPost);
    turnWheel(m_overlay, avatar.center(), -1);
    QCOMPARE(brightArea(), avatar);
    turnWheel(m_overlay, avatar.center(), 1);
    constexpr QRect nextPost(120, 300, 170, 100);
    constexpr QRect nextText(130, 310, 100, 30);
    hover(m_overlay, nextText.center());
    FakeFinder::current->answer({nextText, nextPost, kPage});
    QCOMPARE(brightArea(), nextText);

    // 触摸板滑动得够远才换一层，松手以后的惯性滚动不算。
    const auto swipe = [&](int pixels, Qt::ScrollPhase phase) {
        const QPoint pos = nextText.center();
        QWheelEvent event(pos, m_overlay->mapToGlobal(pos), {0, pixels}, {0, pixels * 8}, Qt::NoButton, Qt::NoModifier,
                          phase, false);
        QApplication::sendEvent(m_overlay, &event);
    };
    swipe(10, Qt::ScrollUpdate);
    QCOMPARE(brightArea(), nextText);
    swipe(200, Qt::ScrollMomentum);
    QCOMPARE(brightArea(), nextText);
    swipe(35, Qt::ScrollUpdate);
    QCOMPARE(brightArea(), nextPost);

    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, nextText.center());
    QCOMPARE(m_overlay->selection(), nextPost);
}

void CaptureTest::tabSwitchesToWholeWindows()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    // 只识别窗口时不去问程序。
    const int count = FakeFinder::current->count;
    hover(m_overlay, kInPost + QPoint(5, 5));
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QTest::qWait(200);
    QCOMPARE(FakeFinder::current->count, count);

    QTest::keyClick(m_overlay, Qt::Key_Tab);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);

    // 切换之前问的，切换以后才回答。
    hover(m_overlay, kInPost);
    QTRY_VERIFY(FakeFinder::current->done);
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kVisibleBackWindow);
}

// 有的程序界面元素极多，回答一次要很久。
void CaptureTest::slowProgramsDoNotBlockPreview()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, {150, 150});
    // 还没有回答时，鼠标怎么移动都不再问，也不影响识别别的窗口。
    for (int i = 0; i < 200; ++i)
        hover(m_overlay, {150 + i, 150});
    QCOMPARE(FakeFinder::current->count, 1);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    hover(m_overlay, {400, 300});
    QCOMPARE(brightArea(), kFrontWindow);
    hover(m_overlay, kInPost);

    // 终于回答了，但是鼠标早就不在那里，直接问现在的位置。
    FakeFinder::current->answer({QRect(140, 140, 30, 30)});
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QTRY_COMPARE(FakeFinder::current->count, 2);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    // 鼠标还在找到的元素里，先显示它。
    hover(m_overlay, kInPost + QPoint(3, 3));
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);
    QTRY_COMPARE(FakeFinder::current->count, 3);

    // 鼠标已经移到另一个窗口，前一个窗口的回答不能用。
    hover(m_overlay, {400, 300});
    FakeFinder::current->answer({QRect(100, 100, 500, 390)});
    QCOMPARE(brightArea(), kFrontWindow);
    QTRY_COMPARE(FakeFinder::current->processId, 11);

    // 选好以后才回答，不影响选区。
    drag(m_overlay, {50, 50}, {200, 200});
    FakeFinder::current->answer({kFrontWindow});
    QCOMPARE(m_overlay->selection(), QRect(50, 50, 150, 150));
    QVERIFY(!FakeFinder::current->done);
}

// 浏览器马上回答大概的元素，再让网页慢慢算准确的。回答得快不代表算得完，问得太密，网页里没算完的会越积越多。
void CaptureTest::fastAnswersDoNotFloodPrograms()
{
    open({plainFrame()}, kWindows);
    QPoint pos(110, 150);
    QElapsedTimer timer;
    for (timer.start(); !timer.hasExpired(500);) {
        pos.rx() = pos.x() < 700 ? pos.x() + 1 : 110;
        hover(m_overlay, pos);
        if (FakeFinder::current->done)
            FakeFinder::current->answer({});
        QTest::qWait(1);
    }
    QVERIFY2(FakeFinder::current->count <= 11, qPrintable(QString::number(FakeFinder::current->count)));
    // 停下来的位置一定会问到。
    QTRY_COMPARE(FakeFinder::current->asked, pos);
}

// 网页第一次只给出大概的元素，准确的结果要再问一次才有；还没打开辅助功能的程序，过一会才有元素。
void CaptureTest::elementsAreLookedUpAgainWhileResting()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer({kPage});
    QCOMPARE(FakeFinder::current->count, 1);
    QTRY_COMPARE(FakeFinder::current->count, 2);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);

    // 鼠标一直不动时，问的次数越来越少，最后不再问。
    QElapsedTimer sinceLast;
    int count = 2;
    for (sinceLast.start(); !sinceLast.hasExpired(2500);) {
        QTest::qWait(10);
        if (!FakeFinder::current->done)
            continue;
        FakeFinder::current->answer(kPostElements);
        ++count;
        sinceLast.start();
    }
    QVERIFY(count <= 6);
}

void CaptureTest::previewWorksOnEveryScreen()
{
    // 窗口横跨两块屏幕，每块屏幕只框自己的部分。
    const int width = kScreenSize.width();
    constexpr QRect window(500, 100, 600, 300);
    open({plainFrame(), plainFrame({width, 0})}, {{window, 0}});
    CaptureOverlay *second = secondOverlay();
    hover(m_overlay, {700, 200});
    QCOMPARE(brightArea(), QRect(500, 100, 300, 300));
    // 键盘在哪块屏幕上都有效，和鼠标的位置无关。
    QTest::keyClick(second, Qt::Key_Tab);
    hover(second, {100, 200});
    QTest::mouseClick(second, Qt::LeftButton, {}, {100, 200});
    QCOMPARE(second->selection(), QRect(0, 100, 300, 300));

    // 一块屏幕上有了选区，另一块不再预览。
    hover(m_overlay, {20, 20});
    QVERIFY(brightArea().isEmpty());
}

// 换到另一个范围时平滑地移过去。大小不同的窗口之间瞬间切换，屏幕会一明一暗地闪。
void CaptureTest::previewGlidesBetweenTargets()
{
    // 刚打开时没有上一个范围，直接显示鼠标所在的窗口。
    QCursor::setPos(150, 300);
    open({plainFrame()}, kWindows);
    QCOMPARE(shownArea(), kVisibleBackWindow);

    // 换到小的窗口：从原来的范围开始，越来越小。
    hover(m_overlay, {400, 300});
    QRect last = kVisibleBackWindow;
    for (int time : {20, 50, 80}) {
        skipMotion(time);
        const QRect area = shownArea();
        QVERIFY(area != last && last.contains(area));
        QVERIFY(area != kFrontWindow && area.contains(kFrontWindow));
        last = area;
    }
    // 不用再动鼠标，很快就到。
    QTRY_COMPARE_WITH_TIMEOUT(shownArea(), kFrontWindow, 400);

    // 还没移到就换了方向，从现在的位置接着走，不跳回去。
    hover(m_overlay, {150, 300});
    skipMotion(40);
    const QRect halfway = shownArea();
    QVERIFY(halfway.contains(kFrontWindow) && halfway != kFrontWindow && halfway != kVisibleBackWindow);
    hover(m_overlay, {400, 300});
    skipMotion(0);
    const QRect turned = shownArea();
    QVERIFY(halfway.contains(turned) && turned != kFrontWindow);

    // 动画没播完就点击，选中的是要去的范围。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(shownArea(), kFrontWindow);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);
    QCursor::setPos(0, 0);
}

// 鼠标扫过一排按钮时，指到的一会是小按钮，一会是空隙后面的大容器。跟着每一个变，亮的地方就忽大忽小。
void CaptureTest::previewIgnoresPassedTargets()
{
    QCursor::setPos(400, 300);
    open({plainFrame()}, kWindows);
    QCOMPARE(shownArea(), kFrontWindow);

    QElapsedTimer timer;
    for (timer.start(); !timer.hasExpired(300);) {
        for (const QPoint &pos : {QPoint(150, 300), QPoint(400, 300)}) {
            hover(m_overlay, pos);
            QTest::qWait(5);
        }
    }
    QCOMPARE(shownArea(), kFrontWindow);
    // 经过别处又回来，停下以后也没有多余的动作。先画完鼠标移动时的变化。
    QCoreApplication::processEvents();
    m_monitor.painted = {};
    QTest::qWait(200);
    QVERIFY(m_monitor.painted.isEmpty());

    // 停在新的地方，很快就移过去。
    hover(m_overlay, {150, 300});
    QTRY_COMPARE_WITH_TIMEOUT(shownArea(), kVisibleBackWindow, 500);

    // 滚轮和 Tab 是明确的操作，不用等。
    hover(m_overlay, kInPost);
    // 先回答之前经过的位置，才会问现在的。
    FakeFinder::current->answer({});
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    QCOMPARE(brightArea(), kPostText);
    const auto *motion = m_session->findChild<QVariantAnimation *>();
    turnWheel(m_overlay, kInPost, 1);
    QCOMPARE(motion->state(), QAbstractAnimation::Running);
    skipMotion();
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    QCOMPARE(motion->state(), QAbstractAnimation::Running);
    QCursor::setPos(0, 0);
}

// 移过去马上点击，预览框还没跟上，选中的也是鼠标下面的，不会是上一个。
void CaptureTest::clickSelectsWhatIsUnderMouse()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, {150, 300});
    QCOMPARE(brightArea(), kVisibleBackWindow);
    hover(m_overlay, {400, 300});
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(shownArea(), kFrontWindow);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);

    // 程序还没回答新位置的元素：上一个位置的正文不在鼠标下面，外面的帖子还在。
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {450, 430});
    QCOMPARE(m_overlay->selection(), kPost);
}

QToolButton *CaptureTest::buttonIn(const QWidget *bar, const QString &text)
{
    for (QToolButton *button : bar->findChildren<QToolButton *>()) {
        if (button->defaultAction()->text() == text)
            return button;
    }
    return nullptr;
}

void CaptureTest::clickButton(const QWidget *bar, const QString &text) const
{
    QToolButton *button = buttonIn(bar, text);
    QVERIFY2(button, qPrintable("找不到按钮：" + text));
    QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
}

QWidget *CaptureTest::scrollWindow(const QString &name) const
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && window->objectName() == name)
            return window;
    }
    return nullptr;
}

CaptureToolbar *CaptureTest::scrollToolbar() const
{
    const QWidget *window = scrollWindow("scrollToolbar");
    return window ? window->findChild<CaptureToolbar *>() : nullptr;
}

void CaptureTest::startLongCapture(const ScrollingPage &page, const QRect &selection)
{
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    clickButton(toolbar(), "长截图");
    // 真实的画面要露出来，滚轮才能滚动下面的网页。
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    QVERIFY(FakeStream::current);
    page.sendFrame();
}

void CaptureTest::dragHandle(QWidget *handle, const QPoint &offset) const
{
    const QPoint grab = handle->mapToGlobal(handle->rect().center());
    QTest::mousePress(handle, Qt::LeftButton);
    for (const QPoint &pos : {grab + offset / 2, grab + offset})
        QTest::mouseMove(handle, handle->mapFromGlobal(pos));
    QTest::mouseRelease(handle, Qt::LeftButton);
}

QImage CaptureTest::stoppedLongCapture() const
{
    clickButton(scrollToolbar(), "长截图");
    // 离屏模式切换窗口要等一会儿，之后快捷键才能用。
    if (!QTest::qWaitForWindowActive(m_overlay))
        return {};
    return exported();
}

QWidget *CaptureTest::magnifier(const CaptureOverlay *overlay) const
{
    auto *lens = overlay->findChild<QWidget *>("magnifier");
    return lens && lens->isVisible() ? lens : nullptr;
}

QString CaptureTest::magnifierText(const QString &name) const
{
    const QWidget *lens = magnifier(m_overlay);
    return lens ? lens->findChild<QLabel *>(name)->text() : QString();
}

void CaptureTest::magnifierShowsPixelsUnderMouse_data()
{
    QTest::addColumn<QPoint>("mouse");
    QTest::newRow("中间") << QPoint(301, 203);
    QTest::newRow("左上角") << QPoint(0, 0);
    QTest::newRow("右下角") << QPoint(kScreenSize.width() - 1, kScreenSize.height() - 1);
}

void CaptureTest::magnifierShowsPixelsUnderMouse()
{
    QFETCH(QPoint, mouse);
    const auto frame = gradientFrame();
    open({frame});
    // 从别处移过来，经过的地方不留下残影。
    hover(m_overlay, {400, 100});
    QVERIFY(repaintsEverythingChangedBy([&] {
        hover(m_overlay, mouse);
        skipMotion();
    }));
    QVERIFY(magnifier(m_overlay));

    // 15×9 个像素放大成方格，鼠标指着的在正中间，屏幕以外是黑色。方格的边上有网格线，所以比较方格的中心。
    constexpr int cell = 11;
    constexpr int border = 2;
    constexpr QPoint middle(7, 4);
    const QImage screen = shown();
    const QPoint topLeft = magnifier(m_overlay)->pos() + QPoint(border, border);
    const QPoint pixel = mouse * kScale;
    for (int row = 0; row < 9; ++row) {
        for (int column = 0; column < 15; ++column) {
            const QPoint source = pixel + QPoint(column, row) - middle;
            const QColor expected = frame.image.valid(source) ? frame.image.pixelColor(source) : Qt::black;
            const QPoint center = topLeft + QPoint(column, row) * cell + QPoint(cell / 2, cell / 2);
            const QColor actual = screen.pixelColor(center * kScale);
            const bool onCross = column == middle.x() || row == middle.y();
            // 十字的横竖两条盖着蓝色，正中间的方格露出原来的颜色。
            if (onCross && QPoint(column, row) != middle)
                QVERIFY2(actual != expected && actual.blue() > actual.red(), qPrintable(actual.name()));
            else
                QCOMPARE(actual, expected);
        }
    }

    QCOMPARE(magnifierText("coordinates"), QString("(%1, %2)").arg(pixel.x()).arg(pixel.y()));
    // 画面是 Display P3，颜色值按 sRGB 显示，和网页、设计稿里的一致。
    const auto toSRgb = QColorSpace(QColorSpace::DisplayP3).transformationToColorSpace(QColorSpace::SRgb);
    QCOMPARE(magnifierText("color"), toSRgb.map(frame.image.pixelColor(pixel)).name());

    // 字数变多时马上能看到全部，色块跟着移动。
    const auto textFits = [this] {
        return std::ranges::all_of(magnifier(m_overlay)->findChildren<QLabel *>(),
                                   [](const QLabel *label) { return label->width() >= label->sizeHint().width(); });
    };
    hover(m_overlay, {0, 0});
    hover(m_overlay, mouse);
    QVERIFY(textFits());
    QVERIFY(repaintsEverythingChangedBy([&] {
        QTest::keyClick(m_overlay, Qt::Key_Shift);
        QVERIFY(textFits());
    }));
}

void CaptureTest::magnifierStaysOnScreen_data()
{
    QTest::addColumn<QPoint>("mouse");
    QTest::addColumn<bool>("onRight");
    QTest::addColumn<bool>("below");
    QTest::newRow("放得下") << QPoint(300, 200) << true << true;
    QTest::newRow("右边放不下") << QPoint(790, 200) << false << true;
    QTest::newRow("下边放不下") << QPoint(300, 590) << true << false;
    QTest::newRow("两边都放不下") << QPoint(790, 590) << false << false;
}

void CaptureTest::magnifierStaysOnScreen()
{
    QFETCH(QPoint, mouse);
    QFETCH(bool, onRight);
    QFETCH(bool, below);
    open({plainFrame()});
    hover(m_overlay, mouse);
    QVERIFY(magnifier(m_overlay));
    const QRect lens = magnifier(m_overlay)->geometry();
    QVERIFY(m_overlay->rect().contains(lens));
    // 不挡住鼠标指着的地方。
    QVERIFY(!lens.contains(mouse));
    QCOMPARE(lens.left() > mouse.x(), onRight);
    QCOMPARE(lens.top() > mouse.y(), below);
}

void CaptureTest::magnifierIsShownOnlyWhileSelecting()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    CaptureOverlay *second = secondOverlay();
    const auto move = [](CaptureOverlay *overlay, const QPoint &pos) { QTest::mouseMove(overlay, pos); };
    // 只在鼠标所在的屏幕上显示。
    hover(second, {300, 200});
    QVERIFY(magnifier(second) && !magnifier(m_overlay));
    hover(m_overlay, {100, 80});
    QVERIFY(magnifier(m_overlay) && !magnifier(second));

    // 框选时一直显示，跟着鼠标走，松开后消失。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {100, 80});
    QVERIFY(magnifier(m_overlay));
    move(m_overlay, {400, 300});
    QCOMPARE(magnifierText("coordinates"), "(800, 600)");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QVERIFY(m_overlay->hasSelection());
    QVERIFY(!magnifier(m_overlay));
    hover(m_overlay, {250, 200});
    QVERIFY(!magnifier(m_overlay));
    hover(second, {300, 200});
    QVERIFY(!magnifier(second));
    // 这时放大镜的按键不起作用。
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(finished.count(), 0);

    // 拖动选区的角时要对准像素，再次显示。移动整个选区时不需要。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(magnifierText("coordinates"), "(800, 600)");
    move(m_overlay, {420, 310});
    QCOMPARE(magnifierText("coordinates"), "(840, 620)");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {420, 310});
    QVERIFY(!magnifier(m_overlay));
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {250, 200});
    move(m_overlay, {260, 210});
    QVERIFY(!magnifier(m_overlay));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {260, 210});
}

void CaptureTest::colorCanBeCopied()
{
    // 这个颜色在 Display P3 里的值和 sRGB 里的不同。
    const QColor color(0x53, 0x0a, 0x5b);
    const QRgb pixel = ui::fromSRgb(QColorSpace::DisplayP3).map(color).rgb();
    QVERIFY(pixel != color.rgb());
    const auto frame = makeFrame({}, [&](int, int) { return pixel; });
    const auto copied = [&](const std::function<void()> &press) {
        QGuiApplication::clipboard()->clear();
        open({frame});
        hover(m_overlay, {300, 200});
        QSignalSpy finished(m_session.get(), &CaptureSession::finished);
        press();
        // 和复制截图一样，复制后截图界面关闭。
        const QString text = QGuiApplication::clipboard()->text();
        return finished.count() == (text.isEmpty() ? 0 : 1) && m_overlay->isVisible() == text.isEmpty()
            ? text
            : "复制和关闭没有同时发生";
    };
    const auto parsed = [](const QString &text) { return ui::parseColor(text).value_or(QColor()); };

    const QString hex = copied([&] { QTest::keyClick(m_overlay, Qt::Key_C); });
    QVERIFY2(hex.startsWith('#') && sameColor(parsed(hex), color), qPrintable(hex));
    // 按 Shift 换成 RGB，下次截图沿用。
    const QString rgb = copied([&] {
        QCOMPARE(magnifierText("color"), hex);
        QTest::keyClick(m_overlay, Qt::Key_Shift);
        QTest::keyClick(m_overlay, Qt::Key_C);
    });
    QVERIFY2(rgb.startsWith("rgb(") && parsed(rgb) == parsed(hex), qPrintable(rgb));
    QCOMPARE(copied([&] { QTest::keyClick(m_overlay, Qt::Key_C); }), rgb);
    QCOMPARE(copied([&] {
                 QTest::keyClick(m_overlay, Qt::Key_Shift);
                 QTest::keyClick(m_overlay, Qt::Key_C);
             }),
             hex);
    // ⌘C 是复制截图，还没有选区时什么也不做。
    QCOMPARE(copied([&] { QTest::keyClick(m_overlay, Qt::Key_C, Qt::ControlModifier); }), "");
}

void CaptureTest::coordinatesCanBeRelative()
{
    const auto openOnSecond = [this] {
        open({plainFrame({kScreenSize.width(), 0}), plainFrame()});
        hover(m_overlay, {30, 20});
    };
    // Windows 上第二块屏幕左上角的位置就是像素，macOS 上要按缩放换算。
#ifdef Q_OS_WIN
    const QString global = "(860, 40)";
#else
    const QString global = "(1660, 40)";
#endif
    openOnSecond();
    // 默认从主屏幕的左上角算起，按 P 后从鼠标所在屏幕的左上角算起。
    QCOMPARE(magnifierText("coordinates"), global);
    QCOMPARE(magnifierText("originHint"), "P: 坐标改从当前屏幕算起");
    // 接收按键的可能是另一块屏幕的窗口。
    QTest::keyClick(secondOverlay(), Qt::Key_P);
    QCOMPARE(magnifierText("coordinates"), "(60, 40)");
    QCOMPARE(magnifierText("originHint"), "P: 坐标改从主屏幕算起");
    // 下次截图沿用。
    openOnSecond();
    QCOMPARE(magnifierText("coordinates"), "(60, 40)");
    QTest::keyClick(m_overlay, Qt::Key_P);
    QCOMPARE(magnifierText("coordinates"), global);
}

void CaptureTest::magnifierCanBeTurnedOff()
{
    QSettings().setValue("magnifier/enabled", false);
    open({plainFrame()});
    hover(m_overlay, {300, 200});
    QVERIFY(!magnifier(m_overlay));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(finished.count(), 0);
    // 其他操作照常。
    drag(m_overlay, {100, 80}, {400, 300});
    QCOMPARE(exported().size(), QSize(300, 220) * kScale);
}

void CaptureTest::pressMouse(QWidget *widget, const QPoint &pos, Qt::KeyboardModifiers modifiers) const
{
    QCursor::setPos(widget->mapToGlobal(pos));
    // 离屏模式会为此发送一次移动。
    QCoreApplication::processEvents();
    // 和系统一样从窗口发送，程序才知道鼠标按着。
    QTest::mousePress(widget->window()->windowHandle(), Qt::LeftButton, modifiers,
                      widget->mapTo(widget->window(), pos));
}

void CaptureTest::releaseMouse(QWidget *widget) const
{
    QWindow *window = widget->window()->windowHandle();
    QTest::mouseRelease(window, Qt::LeftButton, {}, window->mapFromGlobal(QCursor::pos()));
}

void CaptureTest::tapKey(QWidget *widget, Qt::Key key, int count, Qt::KeyboardModifiers modifiers) const
{
    for (int i = 0; i < count; ++i)
        QTest::keyClick(widget->window()->windowHandle(), key, modifiers);
}

void CaptureTest::keysMoveMouse_data()
{
    QTest::addColumn<Qt::Key>("key");
    QTest::addColumn<QPoint>("offset");
    QTest::newRow("W") << Qt::Key_W << QPoint(0, -1);
    QTest::newRow("A") << Qt::Key_A << QPoint(-1, 0);
    QTest::newRow("S") << Qt::Key_S << QPoint(0, 1);
    QTest::newRow("D") << Qt::Key_D << QPoint(1, 0);
    QTest::newRow("上") << Qt::Key_Up << QPoint(0, -1);
    QTest::newRow("左") << Qt::Key_Left << QPoint(-1, 0);
    QTest::newRow("下") << Qt::Key_Down << QPoint(0, 1);
    QTest::newRow("右") << Qt::Key_Right << QPoint(1, 0);
}

void CaptureTest::keysMoveMouse()
{
    QFETCH(Qt::Key, key);
    QFETCH(QPoint, offset);
    constexpr QPoint start(400, 300);
    QCursor::setPos(start);
    open({plainFrame()});
    // 每按一下移动 1 像素，放大镜和预览马上跟上。
    for (int i = 1; i <= 3; ++i) {
        tapKey(m_overlay, key);
        const QPoint pos = start + offset * i;
        QCOMPARE(QCursor::pos(), pos);
        QCOMPARE(magnifierText("coordinates"), QString("(%1, %2)").arg(pos.x() * kScale).arg(pos.y() * kScale));
    }
    // 和 ⌘ 等修饰键一起按时是快捷键，不移动鼠标。
    tapKey(m_overlay, key, 1, Qt::ControlModifier);
    QCOMPARE(QCursor::pos(), start + offset * 3);
}

void CaptureTest::heldKeysKeepMoving()
{
    constexpr QPoint start(100, 100);
    QCursor::setPos(start);
    open({plainFrame()});
    QWindow *window = m_overlay->windowHandle();
    const auto moved = [&] { return QCursor::pos() - start; };

    // 按住时先移动 1 像素，过一会再连续移动，每次 1 像素。系统自动重复的按键不算。
    QTest::keyPress(window, Qt::Key_D);
    QKeyEvent repeated(QEvent::KeyPress, Qt::Key_D, Qt::NoModifier, "d", true);
    QApplication::sendEvent(m_overlay, &repeated);
    QCOMPARE(moved(), QPoint(1, 0));
    QTRY_VERIFY(moved().x() > 20);
    QCOMPARE(moved().y(), 0);
    // 再按住一个方向键就斜着走，相反的两个键抵消。
    QTest::keyPress(window, Qt::Key_S);
    QTRY_VERIFY(moved().y() > 10);
    QTest::keyPress(window, Qt::Key_Left);
    const int x = moved().x();
    const int y = moved().y();
    QTRY_VERIFY(moved().y() > y + 10);
    QCOMPARE(moved().x(), x);
    // 松开后停下。
    for (const Qt::Key key : {Qt::Key_D, Qt::Key_S, Qt::Key_Left})
        QTest::keyRelease(window, key);
    const QPoint stopped = moved();
    QTest::qWait(350);
    QCOMPARE(moved(), stopped);

    // 按住时按下 ⌘，系统不再通知松开，这时也要停下。
    QTest::keyPress(window, Qt::Key_D);
    QTest::keyPress(window, Qt::Key_Control, Qt::ControlModifier);
    const QPoint interrupted = moved();
    QTest::qWait(350);
    QCOMPARE(moved(), interrupted);
    // 截图界面关闭以后也一样。
    QTest::keyPress(window, Qt::Key_D);
    QTest::keyClick(window, Qt::Key_Escape);
    const QPoint closed = moved();
    QTest::qWait(350);
    QCOMPARE(moved(), closed);
}

void CaptureTest::keysStopAtScreenEdges()
{
    QCursor::setPos(kScreenSize.width() - 2, 1);
    open({plainFrame()});
    tapKey(m_overlay, Qt::Key_W, 3);
    QCOMPARE(QCursor::pos().y(), 0);
    // 按到底时能把屏幕的最后一列也框进去。
    pressMouse(m_overlay, {700, 500});
    tapKey(m_overlay, Qt::Key_D, 105);
    tapKey(m_overlay, Qt::Key_S, 105);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(700, 500, 100, 100));
}

void CaptureTest::keysAdjustSelection()
{
    // 按住选区的角，用按键一个像素一个像素地调整，重绘的范围也要跟上。
    const QPoint corner = kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height());
    pressMouse(m_overlay, corner);
    QVERIFY(repaintsEverythingChangedBy([&] { tapKey(m_overlay, Qt::Key_D, 3); }));
    tapKey(m_overlay, Qt::Key_Up, 2);
    QCOMPARE(m_overlay->selection(), kSelection.adjusted(0, 0, 3, -2));
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), kSelection.adjusted(0, 0, 3, -2));

    // 识别出窗口时，用鼠标手抖几个像素不算拖动，用按键移动是有意的。
    open({plainFrame()}, {{QRect(300, 200, 300, 200), 0}});
    pressMouse(m_overlay, {400, 300});
    tapKey(m_overlay, Qt::Key_D, 4);
    tapKey(m_overlay, Qt::Key_S, 3);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(400, 300, 4, 3));
}

void CaptureTest::keysAdjustAnnotations_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("箭头") << Tool::Arrow;
    QTest::newRow("矩形") << Tool::Rectangle;
    QTest::newRow("聚光灯") << Tool::Spotlight;
    QTest::newRow("马赛克") << Tool::Mosaic;
}

void CaptureTest::keysAdjustAnnotations()
{
    QFETCH(Tool, tool);
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(tool)));
    const QImage expected = drawnOnce({200, 150, 105, 98});
    // 画的时候。
    pressMouse(m_overlay, {200, 150});
    QTest::mouseMove(m_overlay, {300, 250});
    QCursor::setPos(300, 250);
    tapKey(m_overlay, Qt::Key_D, 5);
    tapKey(m_overlay, Qt::Key_W, 2);
    releaseMouse(m_overlay);
    QCOMPARE(difference(exported(), expected), "");
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    // 画完以后按住角上或端点的手柄。
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(exported() != expected);
    pressMouse(m_overlay, {300, 250});
    tapKey(m_overlay, Qt::Key_Right, 5);
    tapKey(m_overlay, Qt::Key_Up, 2);
    releaseMouse(m_overlay);
    QCOMPARE(difference(exported(), expected), "");
    // 同时按住 Shift 仍然约束形状或方向。QTest 松开方向键时也会松开 Shift，所以在松开之前取图。
    pressMouse(m_overlay, {305, 248});
    QTest::keyPress(m_overlay->windowHandle(), Qt::Key_Right, Qt::ShiftModifier);
    const QImage constrained = exported();
    QTest::keyRelease(m_overlay->windowHandle(), Qt::Key_Right, Qt::ShiftModifier);
    releaseMouse(m_overlay);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    drag(m_overlay, {200, 150}, {306, 248}, Qt::ShiftModifier);
    QCOMPARE(difference(constrained, exported()), "");
}

void CaptureTest::keysMoveSelectedText()
{
    clickAndType({200, 200}, "文字");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage before = exported();
    // 用鼠标点选中的文字是要编辑它，用按键移动是要移动它，1 个像素也算。
    pressMouse(m_overlay, {210, 212});
    tapKey(m_overlay, Qt::Key_D);
    releaseMouse(m_overlay);
    QVERIFY(!textEditor());
    const QRect inside(QPoint(), before.size() - QSize(kScale, 0));
    QCOMPARE(difference(exported().copy(inside.translated(kScale, 0)), before.copy(inside)), "");

    // 正在编辑时，按住框边上的手柄，按键改变的是框的宽度，不移动光标。
    QVERIFY(openTool(toolSpec(Tool::Text)));
    drag(m_overlay, {200, 300}, {400, 350});
    typeText("一二三");
    QTextEdit *editor = textEditor();
    const int width = editor->width();
    pressMouse(m_overlay, {400, 350});
    QVERIFY(textEditor());
    tapKey(m_overlay, Qt::Key_Left, 5);
    tapKey(m_overlay, Qt::Key_A, 3);
    releaseMouse(m_overlay);
    QCOMPARE(editor->width(), width - 8);
    QCOMPARE(editor->textCursor().position(), 3);
    QCOMPARE(editor->toPlainText(), "一二三");
}

void CaptureTest::keysLeaveInputsAlone()
{
    // 没有按住鼠标时，写文字和输入数值的按键属于输入框，移到头以后也一样。
    clickAndType({200, 200}, "字");
    QCursor::setPos(400, 300);
    QCoreApplication::processEvents();
    for (const Qt::Key key : {Qt::Key_W, Qt::Key_A, Qt::Key_S, Qt::Key_D})
        QTest::keyClick(m_overlay->windowHandle(), key, Qt::NoModifier);
    QCOMPARE(textEditor()->toPlainText(), "字wasd");
    for (const Qt::Key key : {Qt::Key_Right, Qt::Key_Up, Qt::Key_Up, Qt::Key_Left, Qt::Key_Left, Qt::Key_Down})
        tapKey(m_overlay, key, 3);
    QCOMPARE(QCursor::pos(), QPoint(400, 300));

    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    for (const Qt::Key key : {Qt::Key_Up, Qt::Key_Down, Qt::Key_W})
        tapKey(m_overlay, key);
    QCOMPARE(QCursor::pos(), QPoint(400, 300));

    // 点过滑杆以后方向键调数值，W、A、S、D 仍然移动鼠标。
    auto *slider = propertyBar()->findChild<QSlider *>();
    drag(slider, {slider->width() / 4, slider->height() / 2}, {slider->width() / 2, slider->height() / 2});
    const int value = slider->value();
    const QPoint before = QCursor::pos();
    tapKey(m_overlay, Qt::Key_Right);
    QCOMPARE(slider->value(), value + 1);
    QCOMPARE(QCursor::pos(), before);
    tapKey(m_overlay, Qt::Key_D);
    QCOMPARE(slider->value(), value + 1);
    QCOMPARE(QCursor::pos(), before + QPoint(1, 0));
}

void CaptureTest::keysAdjustPins()
{
    constexpr QRect place(300, 200, 200, 100);
    PinnedImage *pin = pinSelection(gradientFrame(), place);
    const auto takesKeys = [&] { return !pin->windowHandle()->flags().testFlag(Qt::WindowDoesNotAcceptFocus); };
    QVERIFY(!takesKeys());
    // 平时按键属于正在使用的程序，按住贴图时才由贴图接收，松开后还回去。
    keyboardReleased = false;
    pressMouse(pin, {100, 50});
    QVERIFY(takesKeys());
    QVERIFY(QTest::qWaitForWindowActive(pin));
    tapKey(pin, Qt::Key_D, 3);
    tapKey(pin, Qt::Key_W, 2);
    QCOMPARE(pin->geometry(), place.translated(3, -2));
    QVERIFY(!keyboardReleased);
    releaseMouse(pin);
    QVERIFY(!takesKeys());
    QVERIFY(keyboardReleased);

    // 拖右下角，长宽比不变。
    pressMouse(pin, {199, 99});
    QVERIFY(QTest::qWaitForWindowActive(pin));
    tapKey(pin, Qt::Key_D, 4);
    QCOMPARE(pin->size(), QSize(204, 102));
    releaseMouse(pin);

    // 标注时一直接收按键，移动图片以后也不还回去。
    annotatePin(pin);
    const QRect before = pin->geometry();
    pressMouse(pin, pin->mapFromGlobal(QPoint(400, 240)));
    tapKey(pin, Qt::Key_D, 3);
    releaseMouse(pin);
    QCOMPARE(pin->geometry().left(), before.left() + 3);
    QVERIFY(takesKeys());
    openShape(Tool::Rectangle, kFilled);
    const QImage blank = copiedPin(pin);
    pressMouse(pin, pin->mapFromGlobal(QPoint(350, 230)));
    tapKey(pin, Qt::Key_D, 10);
    tapKey(pin, Qt::Key_S, 10);
    releaseMouse(pin);
    QVERIFY(copiedPin(pin) != blank);
    // 鼠标在别的程序上面时也能移动。
    QCursor::setPos(10, 10);
    tapKey(pin, Qt::Key_D);
    QCOMPARE(QCursor::pos(), QPoint(11, 10));
}

void CaptureTest::keysAdjustLongCapture()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 300});
    // 按键由工具栏的窗口接收，移动的是把手上的鼠标。
    QWidget *handle = scrollWindow("scrollEnd");
    const int top = handle->y();
    pressMouse(handle, handle->rect().center());
    tapKey(scrollToolbar(), Qt::Key_S, 7);
    tapKey(scrollToolbar(), Qt::Key_Up, 2);
    releaseMouse(handle);
    QCOMPARE(handle->y(), top + 5);
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 600 + 300 + 5 * kScale));
}

void CaptureTest::longCaptureJoinsPage_data()
{
    QTest::addColumn<QPoint>("start");
    QTest::addColumn<QList<QPoint>>("stops");
    QTest::addColumn<int>("step");
    const QPoint down(0, 2222);
    const QPoint right(3001, 0);
    QTest::newRow("向下") << QPoint() << QList{down} << 90;
    QTest::newRow("一次一个像素") << QPoint() << QList{QPoint(0, 40)} << 1;
    QTest::newRow("每次滚大半屏") << QPoint() << QList{down} << 431;
    QTest::newRow("从底部向上") << down << QList{QPoint()} << 90;
    QTest::newRow("先向下再往回滚") << QPoint(0, 1000) << QList{QPoint(0, 1500), QPoint(0, 1300)} << 90;
    QTest::newRow("往回滚过起点") << QPoint(0, 1000) << QList{QPoint(0, 1500), QPoint(0, 300)} << 90;
    QTest::newRow("向右") << QPoint() << QList{right} << 90;
    QTest::newRow("从右边向左") << right << QList{QPoint(), QPoint(500, 0)} << 90;
}

void CaptureTest::longCaptureJoinsPage()
{
    QFETCH(QPoint, start);
    QFETCH(QList<QPoint>, stops);
    QFETCH(int, step);
    ScrollingPage page({5000, 5000});
    page.scroll = start;
    startLongCapture(page);
    if (start.x() != stops.first().x())
        clickButton(scrollToolbar(), "横向");
    page.sendFrame();

    auto *size = scrollWindow("scrollPreview")->findChild<QLabel *>("size");
    QRect expected = page.visible(kSelection, start);
    QCOMPARE(size->text(), "1000 × 600");
    for (const QPoint &stop : stops) {
        page.scrollTo(stop, step);
        expected |= page.visible(kSelection, stop);
        // 尺寸在滚动时一直更新。
        QCOMPARE(size->text(), QString("%1 × %2").arg(expected.width()).arg(expected.height()));
    }
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), expected.size());
    QCOMPARE(difference(page.page.copy(expected), image), "");
    QCOMPARE(image.devicePixelRatio(), kScale);
    QCOMPARE(image.colorSpace(), QColorSpace(QColorSpace::DisplayP3));
    QCOMPARE(qRound(image.dotsPerMeterY() * 0.0254), kImageDpi);
}

// 网页上固定的导航栏、底栏和悬浮按钮只留一份，中间的内容不被它们盖住。
void CaptureTest::longCaptureSkipsFixedParts()
{
    ScrollingPage page;
    const QRect selection(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    const QRect header(selection.topLeft(), QSize(selection.width(), 80));
    const QRect footer(selection.x(), selection.bottom() + 1 - 60, selection.width(), 60);
    const QRect button(selection.right() - 90, selection.bottom() - 200, 60, 60);
    const QRect sidebar(selection.x(), selection.y(), 150, selection.height());
    page.paintFixed = [&](QPainter &painter) {
        painter.fillRect(footer, Qt::blue);
        painter.fillRect(button, Qt::red);
        painter.fillRect(sidebar, Qt::white);
        for (int y = sidebar.top(); y < sidebar.bottom(); y += 40)
            painter.drawText(sidebar.x() + 10, y + 30, QString::number(y * 7919));
        // 半透明的导航栏，下面的内容滚动时它的颜色也在变。
        painter.fillRect(header, QColor(0, 160, 0, 200));
    };
    startLongCapture(page);
    page.scrollTo({0, 1500});
    const QImage down = stoppedLongCapture();
    QCOMPARE(down.size(), QSize(1000, 600 + 1500));
    const QImage expected = page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1500));
    const QRect middle(sidebar.width(), header.height(), 1000 - sidebar.width(), 2100 - 210 - header.height());
    QCOMPARE(difference(expected.copy(middle), down.copy(middle)), "");
    // 底栏只在最下面出现一次。
    QCOMPARE(down.pixelColor(500, 2090), QColor(Qt::blue));

    // 从下往上滚时，导航栏只在最上面。
    page.scroll = {0, 1500};
    startLongCapture(page);
    page.scrollTo({});
    const QImage up = stoppedLongCapture();
    QCOMPARE(up.size(), down.size());
    QCOMPARE(difference(expected.copy(middle), up.copy(middle)), "");
}

void CaptureTest::longCaptureSurvivesFastScrolling()
{
    ScrollingPage page;
    startLongCapture(page);
    const auto *message = scrollWindow("scrollPreview")->findChild<QLabel *>("message");
    page.scrollTo({0, 400});
    QVERIFY(!message->isVisible());
    // 一下滚过了整个选区，中间有一段没见过，接不上，要提示用户。
    page.scroll = {0, 1500};
    page.sendFrame();
    QVERIFY(message->isVisible());
    QVERIFY(message->text().contains("往回滚"));
    // 滚回来接上以后继续。
    page.scroll = {0, 600};
    page.sendFrame();
    QVERIFY(!message->isVisible());
    page.scrollTo({0, 1600});
    const QImage expected = page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1600));
    QCOMPARE(difference(stoppedLongCapture(), expected), "");
}

// 页面没有滚动，只是有东西在动，长图的长度不变。
void CaptureTest::longCaptureIgnoresAnimations()
{
    ScrollingPage page;
    int frame = 0;
    page.paintFixed = [&](QPainter &painter) {
        const QPoint corner = kSelection.topLeft() * kScale + QPoint(300, 100);
        // 一个向下移动的光标，和一个每帧都变的画面。
        painter.fillRect(QRect(corner + QPoint(0, frame * 40), QSize(4, 36)), Qt::black);
        painter.drawText(corner + QPoint(200, 100), QString::number(frame * 7919));
    };
    startLongCapture(page);
    for (frame = 1; frame < 6; ++frame)
        page.sendFrame();
    const auto *preview = scrollWindow("scrollPreview");
    QCOMPARE(preview->findChild<QLabel *>("size")->text(), "1000 × 600");
    QVERIFY(!preview->findChild<QLabel *>("message")->isVisible());
}

// 滚到以后才加载出来的图片，替换掉先截到的空白。
void CaptureTest::longCapturePicksUpLateImages()
{
    ScrollingPage page;
    const QImage loaded = page.page;

    const QRect placeholder(200, 1300, 700, 260);
    QPainter(&page.page).fillRect(placeholder, Qt::white);
    startLongCapture(page);
    page.scrollTo({0, 900});
    page.page = loaded;
    page.sendFrame();
    page.scrollTo({0, 1500});
    QCOMPARE(difference(stoppedLongCapture(), page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1500))), "");
}

void CaptureTest::longCaptureEdgesCanBeDragged_data()
{
    QTest::addColumn<bool>("horizontal");
    // 拖动的是不是起点那一边，以及沿滚动方向拖多远，单位是逻辑像素。
    QTest::addColumn<bool>("start");
    QTest::addColumn<int>("offset");
    for (const bool horizontal : {false, true}) {
        const char *name = horizontal ? "横向" : "纵向";
        QTest::addRow("%s-起点往外", name) << horizontal << true << -23;
        QTest::addRow("%s-起点往里", name) << horizontal << true << 37;
        QTest::addRow("%s-终点往外", name) << horizontal << false << 41;
        QTest::addRow("%s-终点往里", name) << horizontal << false << -19;
    }
}

// 滚轮一次滚好几行，差的一点用鼠标拖动两端补上或者去掉，一个像素一个像素地调。
void CaptureTest::longCaptureEdgesCanBeDragged()
{
    QFETCH(bool, horizontal);
    QFETCH(bool, start);
    QFETCH(int, offset);
    const auto along = [&](int distance) { return horizontal ? QPoint(distance, 0) : QPoint(0, distance); };
    const auto adjusted = [&](QRect rect, int distance) {
        if (start)
            rect.setTopLeft(rect.topLeft() + along(distance));
        else
            rect.setBottomRight(rect.bottomRight() + along(distance));
        return rect;
    };
    ScrollingPage page({5000, 5000});
    // 拖起点时是从后往前滚的。
    const QPoint from = start ? along(700) : QPoint();
    const QPoint to = start ? QPoint() : along(700);
    page.scroll = from;
    if (start)
        page.scroll += along(200);
    const QPoint origin = start ? along(200) : QPoint();
    startLongCapture(page);
    if (horizontal)
        clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo(to + origin);

    QRect expected = page.visible(kSelection, from + origin) | page.visible(kSelection, to + origin);
    expected = adjusted(expected, offset * kScale);
    QWidget *handle = scrollWindow(start ? "scrollStart" : "scrollEnd");
    QCOMPARE(handle->cursor().shape(), horizontal ? Qt::SizeHorCursor : Qt::SizeVerCursor);
    const QPoint before = handle->pos();
    dragHandle(handle, along(offset));
    QCOMPARE(handle->pos(), before + along(offset));
    QCOMPARE(scrollWindow("scrollPreview")->findChild<QLabel *>("size")->text(),
             QString("%1 × %2").arg(expected.width()).arg(expected.height()));

    // 之后还可以接着滚。
    page.scrollTo(to + origin + along(start ? -100 : 100));
    expected = adjusted(expected, start ? -100 : 100);
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), expected.size());
    QCOMPARE(difference(page.page.copy(expected), image), "");
}

// 两块屏幕的缩放不同时，鼠标拖到旁边的屏幕上，把手仍然和它一样高。
void CaptureTest::longCaptureEdgesFollowMouseOffScreen()
{
    ScrollingPage page;
    startLongCapture(page);
    const SecondScreen second;
    QWidget *handle = scrollWindow("scrollEnd");
    const QPoint before = handle->pos();
    const QPoint grab = SecondScreen::place(handle).center();
    SecondScreen::moveMouse(handle, grab, QEvent::MouseButtonPress);
    SecondScreen::moveMouse(handle, {SecondScreen::kLeft + 50, grab.y() + 60});
    SecondScreen::moveMouse(handle, {SecondScreen::kLeft + 50, grab.y() + 60}, QEvent::MouseButtonRelease);
    QCOMPARE(handle->pos(), before + QPoint(0, 60));
}

void CaptureTest::longCaptureEdgesStayInRange()
{
    ScrollingPage page;
    startLongCapture(page);
    const auto *size = scrollWindow("scrollPreview")->findChild<QLabel *>("size");
    // 最多拖到屏幕边缘，往里拖时留下一小段，不会消失。
    dragHandle(scrollWindow("scrollEnd"), {0, 2000});
    QCOMPARE(size->text(), "1000 × 1040");
    dragHandle(scrollWindow("scrollStart"), {0, -2000});
    QCOMPARE(size->text(), "1000 × 1200");
    for (const char *name : {"scrollStart", "scrollEnd"})
        QVERIFY(QRect({}, kScreenSize).contains(scrollWindow(name)->geometry()));
    dragHandle(scrollWindow("scrollStart"), {0, 2000});
    QCOMPARE(size->text(), "1000 × 80");
    dragHandle(scrollWindow("scrollEnd"), {0, -2000});
    QCOMPARE(size->text(), "1000 × 80");

    // 换成横向后把手跟着转过来。第一帧还没到时也可以拖。
    const QImage vertical = scrollWindow("scrollEnd")->grab().toImage();
    clickButton(scrollToolbar(), "横向");
    const QImage horizontal = scrollWindow("scrollEnd")->grab().toImage();
    QVERIFY(looksSame(horizontal.transformed(QTransform().rotate(90)), vertical));
    dragHandle(scrollWindow("scrollEnd"), {50, 0});
    dragHandle(scrollWindow("scrollStart"), {-10, 0});
    page.sendFrame();
    QCOMPARE(size->text(), "1120 × 80");
    // 右键没有作用。
    QTest::mousePress(scrollWindow("scrollEnd"), Qt::RightButton);
    QTest::mouseMove(scrollWindow("scrollEnd"), {60, 5});
    QTest::mouseRelease(scrollWindow("scrollEnd"), Qt::RightButton);
    QCOMPARE(size->text(), "1120 × 80");
}

void CaptureTest::longCaptureCanSwitchDirection()
{
    ScrollingPage page({5000, 5000});
    startLongCapture(page);
    page.scrollTo({0, 500});
    // 换方向后从现在的画面重新开始。
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    const auto *size = scrollWindow("scrollPreview")->findChild<QLabel *>("size");
    QCOMPARE(size->text(), "1000 × 600");
    page.scrollTo({700, 500});
    QCOMPARE(size->text(), "1700 × 600");
    clickButton(scrollToolbar(), "纵向");
    page.sendFrame();
    QCOMPARE(size->text(), "1000 × 600");
    page.scrollTo({700, 900});
    QCOMPARE(size->text(), "1000 × 1000");
    const QRect expected = page.visible(kSelection, {700, 500}).adjusted(0, 0, 0, 400);
    QCOMPARE(difference(stoppedLongCapture(), page.content(expected)), "");
}

// 滚动时工具栏和缩略图是独立的窗口，底色和普通截图的工具栏一样，圆角外面是透明的。
void CaptureTest::longCapturePanelsHaveBackground()
{
    const auto background = [](QWidget *panel) { return panel->grab().toImage().pixelColor(panel->width() / 2, 3); };
    const QColor expected = background(toolbar());
    startLongCapture(ScrollingPage());
    for (const char *name : {"scrollToolbar", "scrollPreview"}) {
        QWidget *window = scrollWindow(name);
        QCOMPARE(background(window), expected);
        QCOMPARE(window->grab().toImage().pixelColor(0, 0).alpha(), 0);
    }
}

void CaptureTest::longCapturePreviewKeepsClear_data()
{
    QTest::addColumn<QRect>("selection");
    QTest::addColumn<QString>("direction");
    QTest::addColumn<bool>("inside");
    for (const char *direction : {"纵向", "横向"}) {
        QTest::addRow("%s-右边放得下", direction) << QRect(100, 200, 400, 200) << direction << false;
        QTest::addRow("%s-只有左边放得下", direction) << QRect(250, 0, 550, 600) << direction << false;
        QTest::addRow("%s-只有上面放得下", direction) << QRect(1, 200, 799, 400) << direction << false;
        QTest::addRow("%s-占满屏幕", direction) << QRect(1, 0, 799, 600) << direction << true;
    }
}

// 缩略图放在选区外面，没有地方时放进选区里，都不和工具栏重叠。
void CaptureTest::longCapturePreviewKeepsClear()
{
    QFETCH(QRect, selection);
    QFETCH(QString, direction);
    QFETCH(bool, inside);
    ScrollingPage page({5000, 5000});
    startLongCapture(page, selection);
    clickButton(scrollToolbar(), direction);
    page.sendFrame();
    const auto check = [&](const QRect &preview, const QRect &panels) {
        QVERIFY(QRect({}, kScreenSize).contains(preview));
        QCOMPARE(preview.intersects(selection), inside);
        QVERIFY(!preview.intersects(panels));
    };
    const QWidget *preview = scrollWindow("scrollPreview");
    check(preview->geometry(), scrollWindow("scrollToolbar")->geometry());
    page.scrollTo(direction == "纵向" ? QPoint(0, 3000) : QPoint(3000, 0), 200);
    check(preview->geometry(), scrollWindow("scrollToolbar")->geometry());
    // 缩略图不挡鼠标，放在选区里面时也能滚动它下面的网页。
    QVERIFY(preview->windowFlags().testFlag(Qt::WindowTransparentForInput));

    // 停下来画标注时也一样。
    clickButton(scrollToolbar(), "箭头");
    check(m_overlay->findChild<QWidget *>("scrollPreview")->geometry(),
          toolbar()->geometry() | propertyBar()->geometry());
}

void CaptureTest::longCapturePreviewFollowsPage()
{
    // 从上到下一段红一段绿，看颜色就知道缩略图显示的是哪里。
    ScrollingPage page;
    const auto paintBlock = [&](int y, const QColor &color) { QPainter(&page.page).fillRect(80, y, 1000, 500, color); };
    paintBlock(0, Qt::red);
    paintBlock(8000, Qt::green);
    startLongCapture(page);
    QWidget *preview = scrollWindow("scrollPreview");
    const auto count = [&](const QColor &color) {
        const QImage image = preview->grab().toImage();
        int pixels = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                pixels += sameColor(image.pixelColor(x, y), color);
        }
        return pixels;
    };
    const int height = preview->height();
    QVERIFY(count(Qt::red) > 1000);
    page.scrollTo({0, 900});
    QVERIFY(preview->height() > height);
    QVERIFY(count(Qt::red) > 1000);
    QCOMPARE(count(Qt::green), 0);
    // 长图太长时不缩成一条细线，只显示现在滚到的附近。
    page.scrollTo({0, 7900}, 200);
    QVERIFY(preview->height() < kScreenSize.height());
    QCOMPARE(count(Qt::red), 0);
    QVERIFY(count(Qt::green) > 1000);
    page.scrollTo({}, 200);
    QVERIFY(count(Qt::red) > 1000);
    QCOMPARE(count(Qt::green), 0);
}

// 长图上可以用全部标注工具，画在看到的位置上，和普通截图一样。
void CaptureTest::longCaptureCanBeAnnotated()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 1700});
    const QImage blank = stoppedLongCapture();
    // 停下来时画面不动，看到的就是刚才滚到的地方。
    const QRect inner = kSelection.adjusted(10, 10, -10, -10);
    const QRect innerPixels(inner.topLeft() * kScale, inner.size() * kScale);
    const QList<QPoint> moved =
        changedPixels(page.screen().copy(innerPixels), shown().copy(innerPixels).convertToFormat(QImage::Format_RGB32));
    QVERIFY(moved.isEmpty());

    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    QVERIFY2(repaintsEverythingChangedBy([&] { draw(spec, {200, 200}, {420, 260}); }), "有残影");
    const QImage drawn = exported();
    QCOMPARE(drawn.size(), blank.size());
    const QList<QPoint> pixels = changedPixels(blank, drawn);
    QVERIFY(!pixels.isEmpty());
    // 聚光灯压暗其余的地方，别的标注只改变画的地方。
    if (spec.tool != Tool::Spotlight) {
        const QRect area = QRect(QPoint(100, 120) * kScale + QPoint(0, 1700), QSize(220, 60) * kScale);
        for (const QPoint &pixel : pixels)
            QVERIFY(area.adjusted(-60, -60, 60, 60).contains(pixel));
    }
    // 画完的标注是选中的，可以移动和删除。
    closeTool();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    if (spec.tool == Tool::Mosaic || spec.tool == Tool::Spotlight || spec.tool == Tool::Text)
        return;
    QCOMPARE(exported(), drawn);
}

void CaptureTest::longCaptureCanBePanned_data()
{
    QTest::addColumn<bool>("horizontal");
    QTest::newRow("纵向") << false;
    QTest::newRow("横向") << true;
}

// 停下来以后，滚轮和缩略图都能翻看长图的其他部分。
void CaptureTest::longCaptureCanBePanned()
{
    QFETCH(bool, horizontal);
    const auto along = [&](int distance) { return horizontal ? QPoint(distance, 0) : QPoint(0, distance); };
    ScrollingPage page({5000, 5000});
    startLongCapture(page);
    if (horizontal)
        clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo(along(2000));
    const QImage image = stoppedLongCapture();

    const auto shownPart = [&] {
        const QRect inner = QRect(kSelection.topLeft() * kScale, kSelection.size() * kScale).adjusted(20, 20, -20, -20);
        return shown().copy(inner).convertToFormat(QImage::Format_RGB32);
    };
    const auto partAt = [&](int start) {
        return image.copy(QRect(along(start), kSelection.size() * kScale).adjusted(20, 20, -20, -20));
    };
    const auto wheel = [&](const QPoint &pixels, const QPoint &angle) {
        const QPointF pos = kSelection.center();
        QWheelEvent event(pos, m_overlay->mapToGlobal(pos), pixels, angle, Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(m_overlay, &event);
    };
    QCOMPARE(difference(partAt(2000), shownPart()), "");
    // 触摸板按像素滚动，横向的长图用左右滑动。
    wheel(along(300), along(300));
    QCOMPARE(difference(partAt(1400), shownPart()), "");
    // 鼠标滚轮只有上下，横向的长图也能用它翻看。
    wheel({}, {0, 120});
    QVERIFY(difference(partAt(1400), shownPart()) != "");
    // 到头就停下，再滚也不动。
    wheel(along(5000), along(5000));
    wheel(along(5000), along(5000));
    QCOMPARE(difference(partAt(0), shownPart()), "");
    // 打开工具后滚轮仍然是翻看，不改粗细。
    QVERIFY(openTool(toolSpecs().first()));
    const int width = propertyBar()->findChild<QSlider *>()->value();
    wheel(along(-200), along(-200));
    QCOMPARE(difference(partAt(400), shownPart()), "");
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), width);

    // 缩略图上点哪里就看哪里，按住可以拖。
    auto *thumbnail = m_overlay->findChild<QWidget *>("thumbnail");
    const QPoint last(thumbnail->width() - 1, thumbnail->height() - 1);
    QTest::mouseClick(thumbnail, Qt::RightButton, {}, last);
    QCOMPARE(difference(partAt(400), shownPart()), "");
    QTest::mousePress(thumbnail, Qt::LeftButton, {}, last);
    QCOMPARE(difference(partAt(2000), shownPart()), "");
    QTest::mouseMove(thumbnail, {1, 1});
    QTest::mouseRelease(thumbnail, Qt::LeftButton, {}, {1, 1});
    QCOMPARE(difference(partAt(0), shownPart()), "");
}

// 停下来以后范围是固定的：拖动空白处不会移动选区或重新框选。双击仍然是复制。
void CaptureTest::longCaptureKeepsSelectionFixed()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 500});
    const QImage image = stoppedLongCapture();
    for (const QPoint &from : {kSelection.center(), kSelection.topLeft(), QPoint(30, 30)}) {
        hover(m_overlay, from);
        QCOMPARE(m_overlay->cursor().shape(), Qt::ArrowCursor);
        drag(m_overlay, from, from + QPoint(50, 40));
        QCOMPARE(exported(), image);
        QVERIFY(toolbar()->isVisible());
    }
    // 没有拼出更长的图时没有可以翻看的，缩略图点了也不动。
    startLongCapture(page);
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 600));
    QTest::mouseClick(m_overlay->findChild<QWidget *>("thumbnail"), Qt::LeftButton, {}, {3, 3});
    QCOMPARE(exported().size(), QSize(1000, 600));

    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const QImage copied = exported();
    doubleClick(m_overlay, kSelection.center());
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), copied);
}

// 画过标注以后还可以接着滚动，标注留在原来的内容上，不管长图往哪边变长。
void CaptureTest::longCaptureContinuesAfterAnnotating()
{
    ScrollingPage page;
    page.scroll = {0, 1000};
    startLongCapture(page);
    clickButton(scrollToolbar(), "矩形");
    QVERIFY(QTest::qWaitForWindowActive(m_overlay));
    QVERIFY(!FakeStream::current);
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    variantButtons()[1]->click();
    drag(m_overlay, {350, 200}, {450, 200});
    // 写了一半的文字也保留。
    clickAndType({150, 300}, "文字");
    const QImage annotated = exported();

    clickButton(toolbar(), "长截图");
    QVERIFY(!m_overlay->isVisible());
    page.sendFrame();
    page.scrollTo({0, 400});
    page.scrollTo({0, 1300});
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), QSize(1000, 600 + 900));
    const QImage continued = image.copy(0, 600, 1000, 600);
    // 噪点的花纹从长图的左上角铺起，长图往上变长后花纹会变，遮住的范围不变。
    const QRect stroke(QPoint(236, 106) * kScale, QSize(128, 28) * kScale);
    const auto withoutStroke = [&](QImage picture) {
        QPainter(&picture).fillRect(QRect(stroke.topLeft() / kScale, stroke.size() / kScale), Qt::white);
        return picture;
    };
    QCOMPARE(difference(withoutStroke(continued), withoutStroke(annotated)), "");
    const QImage original = page.content(page.visible(kSelection, {0, 1000})).copy(stroke);
    QCOMPARE(changedPixels(original, continued.copy(stroke)), changedPixels(original, annotated.copy(stroke)));
}

// 进入长截图之前画的标注，留在原来的内容上。
void CaptureTest::longCaptureKeepsEarlierAnnotations()
{
    ScrollingPage page({5000, 5000});
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage annotated = exported();
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    page.scrollTo({0, 300});
    QCOMPARE(difference(stoppedLongCapture().copy(0, 0, 1000, 600), annotated), "");
    // 换成横向后，滚过去的部分不在长图里，剩下的仍然对得上。
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    page.scrollTo({0, 200});
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo({300, 200});
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), QSize(1300, 600));
    QCOMPARE(image.copy(0, 0, 1000, 400), annotated.copy(0, 200, 1000, 400));
}

// 绘图引擎一次最多画 32767 像素，超过的部分也要能标注。
void CaptureTest::veryLongCaptureCanBeAnnotated()
{
    ScrollingPage page({1360, 36000});
    startLongCapture(page);
    page.scrollTo({0, 34000}, 400);
    const QImage blank = stoppedLongCapture();
    QCOMPARE(blank.size(), QSize(1000, 34600));
    QCOMPARE(difference(page.page.copy(80, 80, 1000, 34600), blank), "");
    for (const Tool tool : {Tool::Rectangle, Tool::Mosaic}) {
        QVERIFY(openTool(toolSpec(tool)));
        variantButtons()[kFilled]->click();
        drag(m_overlay, {200, 200}, {300, 260});
        const QImage drawn = exported();
        const QRect area(200, 34240, 200, 120);
        QCOMPARE(changedPixels(blank.copy(area), drawn.copy(area)).size(), area.width() * area.height());
        const QImage window = shown();
        const QRect onScreen(QPoint(200, 200) * kScale, area.size());
        // 骨架和手柄只在边缘。
        const QRect inner(50, 50, 100, 20);
        QCOMPARE(difference(drawn.copy(area).copy(inner), window.copy(onScreen).copy(inner)), "");
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void CaptureTest::longCaptureCanBeCopiedOrCanceled()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 500});
    QSignalSpy copied(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(scrollToolbar(), Qt::Key_Return);
    QCOMPARE(copied.count(), 1);
    QCOMPARE(difference(QGuiApplication::clipboard()->image(),
                        page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 500))),
             "");
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeStream::current);

    startLongCapture(page);
    QSignalSpy canceled(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(scrollToolbar(), Qt::Key_Escape);
    QCOMPARE(canceled.count(), 1);
    QVERIFY(!scrollToolbar());
    QVERIFY(previousAppRestored);

    startLongCapture(page);
    page.scrollTo({0, 100});
    QTemporaryDir directory;
    saveWith([&](QFileDialog *dialog) {
        // 保存对话框不能被滚动截取的窗口挡住。
        QVERIFY(!scrollToolbar());
        dialog->selectFile(directory.filePath("长图.png"));
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(QImage(directory.filePath("长图.png")).size(), QSize(1000, 1000));

    // 第一帧还没到就复制，得到的是普通截图。
    page.scroll = {};
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    QTest::keyClick(scrollToolbar(), Qt::Key_Return);
    QCOMPARE(difference(QGuiApplication::clipboard()->image(), page.content(page.visible(kSelection, {}))), "");
}

void CaptureTest::longCaptureReportsErrors()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 300});
    FakeStream::current->onError("屏幕录制被停止");
    const auto *message = scrollWindow("scrollPreview")->findChild<QLabel *>("message");
    QVERIFY(message->isVisible());
    QCOMPARE(message->text(), "屏幕录制被停止");
    // 已经拼好的部分还在。
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 900));
}

// 长截图时其他屏幕恢复正常使用。
void CaptureTest::longCaptureFreesOtherScreens()
{
    ScrollingPage page;
    open({{QRect({}, kScreenSize), page.screen()}, plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, {100, 80}, {400, 300});
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    const auto visibleOverlays = [] {
        return std::ranges::count_if(QApplication::topLevelWidgets(), [](const QWidget *window) {
            return qobject_cast<const CaptureOverlay *>(window) && window->isVisible();
        });
    };
    QCOMPARE(visibleOverlays(), 0);
    clickButton(scrollToolbar(), "长截图");
    QCOMPARE(visibleOverlays(), 1);
}

QList<PinnedImage *> CaptureTest::pins() const
{
    QList<PinnedImage *> found;
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *pin = qobject_cast<PinnedImage *>(window))
            found.append(pin);
    }
    return found;
}

PinnedImage *CaptureTest::pinSelection(const platform::ScreenFrame &frame, const QRect &selection)
{
    open({frame});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    const QList<PinnedImage *> before = pins();
    clickButton(toolbar(), "固定在屏幕");
    for (PinnedImage *pin : pins()) {
        if (!before.contains(pin))
            return pin;
    }
    return nullptr;
}

void CaptureTest::dragPin(PinnedImage *pin, const QPoint &from, const QPoint &offset,
                          Qt::KeyboardModifiers modifiers) const
{
    const QPoint start = pin->mapToGlobal(from);
    QTest::mousePress(pin, Qt::LeftButton, modifiers, from);
    for (const QPoint &pos : {start + offset / 2, start + offset})
        QTest::mouseEvent(QTest::MouseMove, pin, Qt::LeftButton, modifiers, pin->mapFromGlobal(pos));
    QTest::mouseRelease(pin, Qt::LeftButton, modifiers, pin->mapFromGlobal(start + offset));
}

void CaptureTest::choosePinMenu(PinnedImage *pin, const QString &text) const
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

QImage CaptureTest::copiedPin(PinnedImage *pin) const
{
    QGuiApplication::clipboard()->clear();
    choosePinMenu(pin, "复制图片");
    return QGuiApplication::clipboard()->image();
}

void CaptureTest::annotatePin(PinnedImage *pin)
{
    choosePinMenu(pin, "标注");
    m_view = pin;
    QVERIFY(toolbar()->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(pin));
}

QImage CaptureTest::shownPin(PinnedImage *pin) const
{
    QImage image(pin->size() * kScale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(kScale);
    pin->render(&image);
    return image;
}

CaptureToolbar *CaptureTest::recordingBar() const
{
    const QWidget *window = scrollWindow("recordingBar");
    if (!window)
        return nullptr;
    const auto bars = window->findChildren<CaptureToolbar *>();
    const auto visible = std::ranges::find_if(bars, &QWidget::isVisible);
    return visible != bars.end() ? *visible : nullptr;
}

QWidget *CaptureTest::recordingFrame() const
{
    return scrollWindow("recordingFrame");
}

void CaptureTest::checkRecordingFrame(const QRect &area, bool canAdjust, QColor *color) const
{
    const QImage image = recordingFrame()->grab().toImage().convertToFormat(QImage::Format_ARGB32);
    const qreal scale = image.devicePixelRatio();
    const QRect inside(area.topLeft() * scale, area.size() * scale);
    const QRect outside = inside.adjusted(-8, -8, 8, 8);
    // 四个角和四条边中间的方块。
    QRegion squares;
    const QPoint center(area.x() + area.width() / 2, area.y() + area.height() / 2);
    for (const int x : {area.x(), center.x(), area.x() + area.width()}) {
        for (const int y : {area.y(), center.y(), area.y() + area.height()}) {
            if (!canAdjust || QPoint(x, y) == center)
                continue;
            QCOMPARE(image.pixelColor(QPoint(x, y) * scale), QColor(Qt::white));
            squares += QRect(QPoint(x - 4, y - 4) * scale, QSize(9, 9) * scale);
        }
    }
    // 只有外面一圈边框和这些方块，里面和远处都是透明的。
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) && (inside.contains(x, y) || !outside.contains(x, y)))
                QVERIFY2(squares.contains(QPoint(x, y)), qPrintable(QString("(%1, %2) 不透明").arg(x).arg(y)));
        }
    }
    const QPoint side = inside.topLeft() + QPoint(inside.width(), inside.height()) / 4;
    const QColor shown = image.pixelColor(side.x(), inside.top() - 2);
    QCOMPARE(shown.alpha(), 255);
    for (const QPoint &pos : {QPoint(inside.left() - 2, side.y()), QPoint(inside.right() + 2, side.y()),
                              QPoint(side.x(), inside.bottom() + 2)})
        QCOMPARE(image.pixelColor(pos), shown);
    if (color)
        *color = shown;
}

QWidget *CaptureTest::recordingEdge(const QPoint &pos) const
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && window->objectName() == "recordingEdge" && window->geometry().contains(pos))
            return window;
    }
    return nullptr;
}

void CaptureTest::dragRecordingEdge(const QPoint &from, const QPoint &to) const
{
    QWidget *edge = recordingEdge(from);
    QVERIFY(edge);
    QTest::mousePress(edge, Qt::LeftButton, {}, edge->mapFromGlobal(from));
    for (const QPoint &pos : {(from + to) / 2, to})
        QTest::mouseMove(edge, edge->mapFromGlobal(pos));
    QTest::mouseRelease(edge, Qt::LeftButton, {}, edge->mapFromGlobal(to));
}

void CaptureTest::openRecorder(const QStringList &options, const QRect &selection)
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    clickButton(toolbar(), "录屏");
    QVERIFY(recordingBar());
    for (const QString &option : options)
        clickButton(recordingBar(), option);
}

void CaptureTest::startRecording(const QStringList &options, const QRect &selection)
{
    openRecorder(options, selection);
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current);
}

void CaptureTest::finishRecording(const QString &button)
{
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(recordingBar(), button);
    QVERIFY(finished.count() || finished.wait());
    QVERIFY(!FakeRecording::current);
    QVERIFY(!recordingBar());
    QVERIFY(!recordingFrame());
}

QStringList CaptureTest::savedRecordings() const
{
    return QDir(m_recordingDir).entryList(QDir::Files);
}

void CaptureTest::answerDialogs(QList<std::function<void(QDialog *)>> answers)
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

bool CaptureTest::isRecordingOptionOn(const QString &text) const
{
    const auto buttons = recordingBar()->findChildren<QToolButton *>();
    return (*std::ranges::find_if(buttons, [&](const auto *button) { return button->defaultAction()->text() == text; }))
        ->isChecked();
}

QString CaptureTest::clickAndAnswer(const QString &text, const QString &choice)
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

QString CaptureTest::copiedFile() const
{
    return QGuiApplication::clipboard()->mimeData()->urls().value(0).toLocalFile();
}

void CaptureTest::recordingShowsLiveScreen()
{
    openRecorder();
    // 露出真实的画面，点击交给下面的程序，可以把别的窗口拖进来。
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(!secondOverlay()->isVisible());
    QVERIFY(recordingFrame()->windowFlags().testFlag(Qt::WindowTransparentForInput));

    QCOMPARE(recordingFrame()->geometry(), QRect({}, kScreenSize));

    // 开始录制后边框的颜色变了，才知道正在录。
    QColor waiting;
    checkRecordingFrame(kSelection, true, &waiting);
    clickButton(recordingBar(), "开始录制");
    QColor recording;
    checkRecordingFrame(kSelection, false, &recording);
    QVERIFY(waiting != recording);
    // 录制时没有退回截图和改选项的按钮。
    for (const QToolButton *button : recordingBar()->findChildren<QToolButton *>())
        QVERIFY((QStringList{"完成", "复制", "放弃"}).contains(button->text()));
}

void CaptureTest::recordingAreaCanBeAdjusted_data()
{
    selectionCanBeAdjusted_data();
}

// 开始录制之前，可以像截图时一样拖动边和角。
void CaptureTest::recordingAreaCanBeAdjusted()
{
    QFETCH(QPoint, from);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    // 选区在第二块屏幕上。
    const QPoint origin(kScreenSize.width(), 0);
    open({plainFrame(origin), plainFrame()});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "录屏");
    QWidget *edge = recordingEdge(origin + from);
    // 里面的点击交给下面的程序。
    QCOMPARE(edge == nullptr, cursor == Qt::SizeAllCursor);
    if (!edge)
        return;

    // Windows 上鼠标会穿过全透明的地方。
    QVERIFY(edge->grab().toImage().pixelColor(edge->rect().center()).alpha() > 0);
    hover(edge, edge->mapFromGlobal(origin + from));
    QCOMPARE(edge->cursor().shape(), cursor);
    const QWidget *bar = recordingBar()->window();
    const int gap = bar->y() - kSelection.bottom();
    dragRecordingEdge(origin + from, origin + from + QPoint(30, 20));
    checkRecordingFrame(expected, true);
    // 工具栏跟着移动，边可以在新的位置接着拖。松开以后移动鼠标不再改变范围。
    QCOMPARE(bar->y() - expected.bottom(), gap);
    edge = recordingEdge(origin + expected.topLeft());
    QVERIFY(edge);
    hover(edge, {0, 0});
    clickButton(recordingBar(), "开始录制");
    QCOMPARE(FakeRecording::current->options.area, QRectF(expected.translated(origin)));
    QCOMPARE(FakeRecording::current->options.size, expected.size() * kScale);
}

void CaptureTest::recordingAreaStaysOnScreen()
{
    openRecorder();
    const int right = kSelection.x() + kSelection.width();
    const int bottom = kSelection.y() + kSelection.height();
    // 最多拖到屏幕边缘，之后还能拖回来。
    dragRecordingEdge({right, bottom}, {2000, 2000});
    const QImage frame = recordingFrame()->grab().toImage();
    QVERIFY(frame.pixelColor(frame.width() - 1, frame.height() / 2).alpha() > 0);
    QVERIFY(frame.pixelColor(frame.width() / 2, frame.height() - 1).alpha() > 0);
    dragRecordingEdge({kScreenSize.width() - 1, 200}, {right - 1, 200});
    dragRecordingEdge({200, kScreenSize.height() - 1}, {200, bottom - 1});
    checkRecordingFrame(kSelection, true);
    // 旁边的屏幕不受影响。
    dragRecordingEdge({right, 200}, {2000, 200});
    QVERIFY(!recordingEdge({kScreenSize.width(), 200}));
    dragRecordingEdge({kScreenSize.width() - 1, 200}, {right - 1, 200});
    // 拖到和对边重合时范围不消失。
    dragRecordingEdge({right, 200}, {kSelection.x(), 200});
    QVERIFY(recordingEdge({kSelection.x(), 200}));
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current->options.area.width() > 0);
    QCOMPARE(FakeRecording::current->options.area.height(), kSelection.height());
}

// 两块屏幕的缩放不同时，鼠标拖到旁边的屏幕上，边仍然和它一样高。
void CaptureTest::recordingAreaFollowsMouseOffScreen()
{
    openRecorder();
    const SecondScreen second;
    const QPoint corner = kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height());
    QWidget *edge = recordingEdge(corner);
    SecondScreen::moveMouse(edge, corner, QEvent::MouseButtonPress);
    SecondScreen::moveMouse(edge, {SecondScreen::kLeft + 50, 500});
    SecondScreen::moveMouse(edge, {SecondScreen::kLeft + 50, 500}, QEvent::MouseButtonRelease);
    clickButton(recordingBar(), "开始录制");
    QCOMPARE(FakeRecording::current->options.area, QRectF(kSelection.topLeft(), QPointF(kScreenSize.width(), 500)));
}

void CaptureTest::keysAdjustRecordingArea()
{
    openRecorder();
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    const QPoint grab(kSelection.x() + kSelection.width(), 200);
    // 右键没有作用。
    QWidget *edge = recordingEdge(grab);
    QTest::mousePress(edge, Qt::RightButton, {}, edge->mapFromGlobal(grab));
    QTest::mouseMove(edge, edge->mapFromGlobal(grab + QPoint(40, 0)));
    QTest::mouseRelease(edge, Qt::RightButton, {}, edge->mapFromGlobal(grab));
    checkRecordingFrame(kSelection, true);

    // 按键由工具栏的窗口接收，移动的是边上的鼠标。拖动途中字母键不触发快捷键。
    pressMouse(edge, edge->mapFromGlobal(grab));
    tapKey(recordingBar(), Qt::Key_D, 7);
    tapKey(recordingBar(), Qt::Key_Left, 2);
    tapKey(recordingBar(), Qt::Key_R);
    QVERIFY(recordingBar());
    releaseMouse(edge);
    checkRecordingFrame(kSelection.adjusted(0, 0, 5, 0), true);
}

void CaptureTest::recordingAreaIsFixedOnceStarted()
{
    openRecorder();
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    // 还没有松开鼠标就按回车开始。
    const QPoint grab(kSelection.x() + kSelection.width(), 200);
    QWidget *edge = recordingEdge(grab);
    pressMouse(edge, edge->mapFromGlobal(grab));
    tapKey(recordingBar(), Qt::Key_D, 6);
    tapKey(recordingBar(), Qt::Key_Return);
    QVERIFY(FakeRecording::current);
    const QRect area = kSelection.adjusted(0, 0, 6, 0);
    tapKey(recordingBar(), Qt::Key_D, 6);
    QCOMPARE(FakeRecording::current->options.area, QRectF(area));
    checkRecordingFrame(area, false);
    // 边上的点击也交给下面的程序。
    for (const QPoint &pos : {area.topLeft(), area.topRight(), area.bottomLeft(), area.bottomRight()})
        QVERIFY(!recordingEdge(pos));
    QTest::mouseRelease(recordingBar()->window()->windowHandle(), Qt::LeftButton);
}

void CaptureTest::fullScreenRecordingIsNotAdjusted()
{
    openRecorder();
    const QPoint corner = kSelection.topLeft();
    dragRecordingEdge(corner, corner + QPoint(30, 20));
    const QRect adjusted = kSelection.adjusted(30, 20, 0, 0);
    clickButton(recordingBar(), "全屏");
    for (const QPoint &pos : {QPoint(), QPoint(400, 0), adjusted.topLeft(), adjusted.bottomRight()})
        QVERIFY(!recordingEdge(pos));
    // 贴着屏幕边缘的边框画在里面，没有调整大小的方块。
    const QImage frame = recordingFrame()->grab().toImage();
    QCOMPARE(frame.pixelColor(0, 0), frame.pixelColor(frame.width() / 4, 0));
    // 换回选区，还是调整过的范围，可以接着调整。
    clickButton(recordingBar(), "选区");
    checkRecordingFrame(adjusted, true);
    dragRecordingEdge(adjusted.topLeft(), corner);
    checkRecordingFrame(kSelection, true);
}

void CaptureTest::adjustedRecordingAreaIsKept()
{
    const auto frame = gradientFrame();
    openWithSelection(frame);
    const QPoint corner = kSelection.topLeft();
    const QRect adjusted = kSelection.adjusted(30, 20, 0, 0);
    // 回到截图时选区在屏幕上的位置不变。
    clickButton(toolbar(), "录屏");
    dragRecordingEdge(corner, adjusted.topLeft());
    clickButton(recordingBar(), "录屏");
    QVERIFY(!recordingEdge(adjusted.topLeft()));
    QCOMPARE(difference(exported(), frame.image.copy(QRect(adjusted.topLeft() * kScale, adjusted.size() * kScale))),
             "");
    clickButton(toolbar(), "录屏");
    checkRecordingFrame(adjusted, true);
    clickButton(recordingBar(), "录屏");

    // 长图的范围在滚动时已经定好，只调整录屏的范围。
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 200});
    const QImage longImage = stoppedLongCapture();
    clickButton(toolbar(), "录屏");
    dragRecordingEdge(corner, adjusted.topLeft());
    checkRecordingFrame(adjusted, true);
    clickButton(recordingBar(), "录屏");
    QCOMPARE(difference(exported(), longImage), "");
}

// 声音和画面效果是两类选项，中间有分隔线。
void CaptureTest::recordingButtonsAreGrouped()
{
    openRecorder();
    QStringList names;
    const QLayout *layout = recordingBar()->layout();
    for (int i = 0; i < layout->count(); ++i) {
        const auto *button = qobject_cast<QToolButton *>(layout->itemAt(i)->widget());
        names.append(button ? button->text() : "|");
    }
    QCOMPARE(names.join(' '),
             "录屏 | 选区 全屏 | MP4 WebM GIF | 电脑声音 麦克风 | 水波纹 凹陷 按键 | 退出截图 开始录制");
}

// 文字按钮和图标按钮的底色一样高，上下对齐。
void CaptureTest::recordingButtonsAreAligned()
{
    openRecorder();
    CaptureToolbar *bar = recordingBar();
    // 鼠标停在按钮上时，底色的上边和下边到工具栏顶部的距离，单位是像素。
    const auto highlight = [bar](const QToolButton *button) {
        // 离屏模式下边框的窗口盖着工具栏，所以直接发给工具栏的窗口。
        QTest::mouseMove(bar->window()->windowHandle(), button->mapTo(bar->window(), button->rect().center()));
        const QImage image = bar->grab().toImage();
        const qreal scale = image.devicePixelRatio();
        // 按钮左边的内边距里没有文字和图标，只有底色。
        const int x = qRound((button->x() + 3) * scale);
        const QRgb blank = image.pixel(qRound(2 * scale), image.height() / 2);
        int top = image.height() / 2;
        int bottom = top;
        while (top > 0 && image.pixel(x, top - 1) != blank)
            --top;
        while (bottom < image.height() - 1 && image.pixel(x, bottom + 1) != blank)
            ++bottom;
        return std::pair(top, bottom);
    };
    const auto expected = highlight(buttonIn(bar, "麦克风"));
    QVERIFY(expected.second - expected.first > bar->height() / 2);
    for (const QToolButton *button : bar->findChildren<QToolButton *>())
        QVERIFY2(highlight(button) == expected, qPrintable("没有对齐：" + button->text()));
}

void CaptureTest::recordingCanBeLeft()
{
    openWithSelection();
    draw(toolSpec(Tool::Rectangle), {200, 150}, {300, 250});
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    draw(toolSpec(Tool::Rectangle), {200, 150}, {300, 250});
    const QImage annotated = exported();
    QTest::keyClick(m_overlay, Qt::Key_R);
    QVERIFY(recordingBar());
    QVERIFY(!propertyBar()->isVisible());
    // 误按时再按一次就回去，画好的标注还在。
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    QTest::keyClick(recordingBar(), Qt::Key_R);
    QVERIFY(!recordingBar());
    QVERIFY(!recordingFrame());
    QVERIFY(!recordingEdge(kSelection.topLeft()));
    QVERIFY(m_overlay->isVisible());
    QCOMPARE(difference(exported(), annotated), "");

    clickButton(toolbar(), "录屏");
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(recordingBar(), Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

void CaptureTest::recordingCoversSelectionOrScreen_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<bool>("fullScreen");
    QTest::addColumn<QRectF>("area");
    QTest::addColumn<QSize>("size");
    constexpr QRectF selection(110, 90, 301, 201);
    constexpr QRectF screen(QPointF(), kScreenSize);
    QTest::newRow("MP4 选区") << "MP4" << false << selection << QSize(602, 402);
    QTest::newRow("MP4 全屏") << "MP4" << true << screen << kScreenSize * kScale;
    QTest::newRow("WebM 选区") << "WebM" << false << selection << QSize(602, 402);
    QTest::newRow("WebM 全屏") << "WebM" << true << screen << kScreenSize * kScale;
    // GIF 按屏幕上看到的大小录。宽和高是单数时少录 1 像素，不缩放画面。
    QTest::newRow("GIF 选区") << "GIF" << false << QRectF(110, 90, 300, 200) << QSize(300, 200);
    QTest::newRow("GIF 全屏") << "GIF" << true << screen << kScreenSize;
}

void CaptureTest::recordingCoversSelectionOrScreen()
{
    QFETCH(QString, format);
    QFETCH(bool, fullScreen);
    QFETCH(QRectF, area);
    QFETCH(QSize, size);
    // 选区在第二块屏幕上，只录那一块。
    const QPoint origin(kScreenSize.width(), 0);
    open({plainFrame(origin), plainFrame()});
    drag(m_overlay, {110, 90}, {411, 291});
    clickButton(toolbar(), "录屏");
    clickButton(recordingBar(), format);
    clickButton(recordingBar(), "全屏");
    if (!fullScreen)
        clickButton(recordingBar(), "选区");
    // 工具栏总是在屏幕里面。
    QVERIFY(QRect(origin, kScreenSize).contains(recordingBar()->window()->geometry()));
    QCOMPARE(recordingFrame()->geometry(), QRect(origin, kScreenSize));
    // 录整块屏幕时边框画在屏幕里面，也看得到。
    QCOMPARE(recordingFrame()->grab().toImage().pixelColor(1, 1).alpha() > 0, fullScreen);
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current);

    const platform::RecordingOptions &options = FakeRecording::current->options;
    QCOMPARE(options.area, area.translated(origin));
    QCOMPARE(options.size, size);
    QCOMPARE(options.framesPerSecond, format == "GIF" ? 12 : 30);
    QVERIFY(!options.systemAudio);
    QVERIFY(!options.microphone);
    QCOMPARE(options.mp4Path.isEmpty(), format != "MP4");
}

void CaptureTest::recordingSizeIsLimited_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<QSize>("screen");
    QTest::addColumn<QSize>("size");
    QTest::newRow("MP4") << "MP4" << QSize(2560, 1440) << QSize(3840, 2160);
    QTest::newRow("MP4 很长") << "MP4" << QSize(3000, 200) << QSize(4096, 272);
    QTest::newRow("WebM") << "WebM" << QSize(2560, 1440) << QSize(2560, 1440);
    QTest::newRow("GIF") << "GIF" << QSize(2560, 1440) << QSize(1364, 768);
}

void CaptureTest::recordingSizeIsLimited()
{
    QFETCH(QString, format);
    QFETCH(QSize, screen);
    QFETCH(QSize, size);
    QImage image(screen * kScale, QImage::Format_RGB32);
    image.fill(Qt::white);
    image.setDevicePixelRatio(kScale);
    open({{QRect({}, screen), image}});
    drag(m_overlay, {300, 50}, {600, 150});
    clickButton(toolbar(), "录屏");
    clickButton(recordingBar(), format);
    clickButton(recordingBar(), "全屏");
    clickButton(recordingBar(), "开始录制");
    const platform::RecordingOptions &options = FakeRecording::current->options;
    QCOMPARE(options.size, size);
    // 画面不变形，最多在边上少录一点。
    const qreal scale = qreal(size.width()) / options.area.width();
    QVERIFY(std::abs(options.area.height() * scale - size.height()) < 0.01);
    QVERIFY((screen.width() - options.area.width()) * scale < 2);
    QVERIFY((screen.height() - options.area.height()) * scale < 2);
}

void CaptureTest::clicksAreShownInRecording_data()
{
    QTest::addColumn<QStringList>("options");
    QTest::addColumn<Qt::MouseButton>("button");
    // 默认显示水波纹。
    QTest::newRow("水波纹") << QStringList{} << Qt::LeftButton;
    QTest::newRow("水波纹 右键") << QStringList{} << Qt::RightButton;
    QTest::newRow("凹陷") << QStringList{"凹陷"} << Qt::LeftButton;
    QTest::newRow("凹陷 GIF") << QStringList{"GIF", "凹陷"} << Qt::LeftButton;
}

void CaptureTest::clicksAreShownInRecording()
{
    QFETCH(QStringList, options);
    QFETCH(Qt::MouseButton, button);
    startRecording(options);
    const QImage blank = FakeRecording::blank();
    QCOMPARE(difference(FakeRecording::send(blank, 0), blank), "");

    // 两次点击各自显示，互不影响。
    const QList<QPoint> clicks{{150, 100}, {400, 200}};
    FakeOutsideClicks::press(button, kSelection.topLeft() + clicks[0]);
    QVERIFY(FakeOutsideClicks::reachedPage);
    QList<QRect> changed;
    for (int time = 30; time <= 330; time += 30) {
        if (time == 180)
            FakeOutsideClicks::press(button, kSelection.topLeft() + clicks[1]);
        QRegion region;
        for (const QPoint &pixel : changedPixels(blank, FakeRecording::send(blank, time)))
            region += QRect(pixel, QSize(1, 1));
        changed.append(region.boundingRect());
    }
    const qreal scale = blank.width() / qreal(kSelection.width());
    const QRect around(clicks[0] * scale - QPoint(80, 80) * scale, QSize(160, 160) * scale);
    QVERIFY(changed[2].contains(clicks[0] * scale));
    QVERIFY(around.contains(changed[2]));
    QVERIFY(changed[8].contains(clicks[1] * scale));
    // 过一会儿就消失。
    FakeRecording::send(blank, 900);
    QCOMPARE(difference(FakeRecording::send(blank, 930), blank), "");
}

void CaptureTest::clicksCanBeHidden()
{
    // 再点一次选中的效果就关掉。
    startRecording({"水波纹"});
    QVERIFY(!FakeOutsideClicks::current);
}

void CaptureTest::dentPushesScreenIn()
{
    startRecording({"凹陷"});
    // 一圈黑线，圆心是点击的位置。
    QImage frame = FakeRecording::blank();
    const QPoint center(400, 300);
    constexpr int kRadius = 50;
    {
        QPainter painter(&frame);
        painter.setPen(QPen(Qt::black, 4));
        painter.drawEllipse(center, kRadius, kRadius);
    }
    // 从圆心往右、往左，第一个深色像素离圆心多远。
    const auto distance = [&](const QImage &image, int step) {
        int offset = 0;
        while (qGray(image.pixel(center.x() + offset * step, center.y())) > 100)
            ++offset;
        return offset;
    };
    FakeOutsideClicks::press(Qt::LeftButton, kSelection.topLeft() + center / kScale);
    int smallest = kRadius;
    for (int time = 0; time <= 150; time += 30) {
        const QImage shown = FakeRecording::send(frame, time);
        smallest = std::min(smallest, distance(shown, 1));
        // 陷下去的画面仍然是对称的。
        QVERIFY(std::abs(distance(shown, 1) - distance(shown, -1)) <= 2);
    }
    // 陷进屏幕里的内容离得远，看起来变小了。
    QVERIFY2(smallest < kRadius * 0.9 && smallest > kRadius / 2, qPrintable(QString::number(smallest)));
    // 点在录屏范围的角上时，只改变画面里的部分。
    FakeRecording::send(frame, 1000);
    FakeOutsideClicks::press(Qt::LeftButton, kSelection.topLeft());
    FakeRecording::send(frame, 1030);
    QVERIFY(!changedPixels(frame, FakeRecording::send(frame, 1090)).isEmpty());
}

// 陷下去的形状靠弯折的画面看出来，亮度几乎不变，空白处只有一圈很淡的反光。
void CaptureTest::dentHasNoShadow()
{
    startRecording({"凹陷"});
    int start = 0;
    for (const QColor &color : {QColor(Qt::white), QColor(200, 205, 210), QColor(30, 30, 36)}) {
        QImage frame = FakeRecording::blank();
        frame.fill(color);
        const QPoint center(400, 300);
        FakeOutsideClicks::press(Qt::LeftButton, kSelection.topLeft() + center / kScale);
        int strongest = 0;
        for (int time = 0; time <= 600; time += 30) {
            const QImage shown = FakeRecording::send(frame, start + time);
            for (const QPoint &pixel : changedPixels(frame, shown))
                strongest = std::max(strongest, std::abs(qGray(shown.pixel(pixel)) - qGray(color.rgb())));
            // 鼠标点的地方不变暗，也不变亮。
            QCOMPARE(shown.pixelColor(center), color);
        }
        QVERIFY2(strongest >= 6 && strongest <= 40, qPrintable(QString::number(strongest)));
        start += 1000;
    }
}

void CaptureTest::keysAreShownInRecording()
{
    keyPressesAllowed = true;
    startRecording({"按键"});
    const QImage blank = FakeRecording::blank();
    const auto shownArea = [&](qint64 time) {
        QRegion region;
        for (const QPoint &pixel : changedPixels(blank, FakeRecording::send(blank, time)))
            region += QRect(pixel, QSize(1, 1));
        return region.boundingRect();
    };
    QVERIFY(shownArea(0).isEmpty());
    FakeKeyPresses::current->onPress(Qt::ControlModifier | Qt::Key_C);
    const QRect one = shownArea(100);
    // 在左下角。
    const QRect corner(0, blank.height() - 120, 300, 120);
    QVERIFY(!one.isEmpty() && corner.contains(one));
    // 接着按的排在后面。
    FakeKeyPresses::current->onPress(Qt::ControlModifier | Qt::Key_V);
    const QRect two = shownArea(500);
    QCOMPARE(two.topLeft(), one.topLeft());
    QVERIFY(two.width() > one.width() * 3 / 2);
    // 先按的先消失，剩下的移到最左边。
    const QRect rest = shownArea(2000);
    QCOMPARE(rest.topLeft(), one.topLeft());
    QVERIFY(rest.width() < two.width());
    shownArea(3000);
    QVERIFY(shownArea(3030).isEmpty());

    // 停止以后不再监听。
    finishRecording();
    QVERIFY(!FakeKeyPresses::current);
}

void CaptureTest::manyKeysFitInRecording()
{
    keyPressesAllowed = true;
    startRecording({"按键"}, {100, 80, 160, 120});
    const QImage blank = FakeRecording::blank();
    for (int key = Qt::Key_A; key <= Qt::Key_Z; ++key)
        FakeKeyPresses::current->onPress(Qt::Key(key));
    const auto shown = [&] {
        QRegion region;
        for (const QPoint &pixel : changedPixels(blank, FakeRecording::send(blank, 100)))
            region += QRect(pixel, QSize(1, 1));
        return region.boundingRect();
    };
    // 放不下时只留最近按的，右边也留出空隙。
    const QRect area = shown();
    QVERIFY(area.width() > blank.width() / 2);
    QVERIFY(area.right() < blank.width() - area.left() + 2);
}

void CaptureTest::keysNeedAccess()
{
    openRecorder();
    // 录屏的窗口层级比对话框高，不能盖着它。
    bool isCovered = true;
    QTimer::singleShot(50, this, [&] {
        isCovered = !QApplication::activeModalWidget() || recordingFrame() || recordingEdge(kSelection.topLeft());
    });
    QCOMPARE(clickAndAnswer("按键", "取消"), "显示按键需要“输入监控”权限");
    QVERIFY(!isCovered);
    QVERIFY(!accessSettingsOpened);
    QVERIFY(!isRecordingOptionOn("按键"));
    // 对话框关闭后还能继续。
    QVERIFY(recordingBar()->isVisible() && recordingFrame()->isVisible());
    QVERIFY(recordingEdge(kSelection.topLeft()));
    clickAndAnswer("按键", "打开系统设置");
    QVERIFY(accessSettingsOpened);
    QVERIFY(!isRecordingOptionOn("按键"));
    clickButton(recordingBar(), "开始录制");
    QVERIFY(!FakeKeyPresses::current);
}

void CaptureTest::microphoneNeedsAccess_data()
{
    QTest::addColumn<QString>("format");
    QTest::newRow("MP4") << "MP4";
    QTest::newRow("WebM") << "WebM";
}

void CaptureTest::microphoneNeedsAccess()
{
    QFETCH(QString, format);
    openRecorder({format});
    QCOMPARE(clickAndAnswer("麦克风", "取消"), "没有使用麦克风的权限");
    QVERIFY(!accessSettingsOpened);
    clickAndAnswer("麦克风", "打开系统设置");
    QVERIFY(accessSettingsOpened);
    QVERIFY(!isRecordingOptionOn("麦克风"));

    microphoneWillBeAllowed = true;
    clickButton(recordingBar(), "麦克风");
    QVERIFY(QTest::qWaitFor([this] { return isRecordingOptionOn("麦克风"); }));
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current->options.microphone);
}

void CaptureTest::microphoneAnsweredAfterLeaving()
{
    microphoneWillBeAllowed = true;
    openRecorder();
    clickButton(recordingBar(), "麦克风");
    // 系统还在问的时候就退出录屏。
    clickButton(recordingBar(), "录屏");
    QVERIFY(!recordingBar());
    QVERIFY(QTest::qWaitFor([] { return microphoneAllowed; }));
    clickButton(toolbar(), "录屏");
    QVERIFY(!isRecordingOptionOn("麦克风"));
    clickButton(recordingBar(), "麦克风");
    QVERIFY(isRecordingOptionOn("麦克风"));
}

void CaptureTest::gifHasNoSound()
{
    microphoneAllowed = true;
    openRecorder({"电脑声音", "麦克风", "GIF"});
    const auto buttons = recordingBar()->findChildren<QToolButton *>();
    for (const QString &name : {"电脑声音", "麦克风"}) {
        const auto sound = std::ranges::find_if(
            buttons, [&](const QToolButton *button) { return button->defaultAction()->text() == name; });
        QVERIFY(!(*sound)->isEnabled());
    }
    clickButton(recordingBar(), "开始录制");
    QVERIFY(!FakeRecording::current->options.systemAudio);
    QVERIFY(!FakeRecording::current->options.microphone);
}

void CaptureTest::systemAudioIsRecorded()
{
    // 只录电脑的声音，不需要麦克风的权限。
    startRecording({"MP4", "电脑声音"});
    QVERIFY(FakeRecording::current->options.systemAudio);
    QVERIFY(!FakeRecording::current->options.microphone);
}

void CaptureTest::gifPlaysRecording()
{
    startRecording({"GIF"});
    // 方块一步步往右移，中间停一会儿。
    const auto frame = [](int step) {
        QImage image = FakeRecording::blank();
        QPainter(&image).fillRect(20 + step * 30, 40, 60, 50, Qt::blue);
        return image;
    };
    const QList<std::pair<int, int>> sent{{0, 0}, {83, 1}, {167, 2}, {250, 2}, {1000, 2}, {1083, 3}, {1500, 3}};
    for (const auto &[time, step] : sent)
        FakeRecording::send(frame(step), time);
    const QImage last = frame(3);
    finishRecording("复制");

    QImageReader reader(copiedFile());
    QCOMPARE(reader.format(), "gif");
    QCOMPARE(reader.loopCount(), -1);
    // 没有变化的画面不重复保存，只是显示得久一些。
    QCOMPARE(reader.imageCount(), 4);
    const QList<int> delays{80, 90, 910};
    for (int step = 0; step < 4; ++step) {
        const QImage image = reader.read();
        QCOMPARE(image.pixelColor(20 + step * 30 + 5, 60), QColor(Qt::blue));
        QCOMPARE(image.pixelColor(20 + step * 30 - 5, 60), QColor(Qt::white));
        if (step < delays.size())
            QCOMPARE(reader.nextImageDelay(), delays[step]);
        else
            QCOMPARE(difference(image.convertToFormat(QImage::Format_RGB32), last), "");
    }
}

void CaptureTest::gifKeepsColors()
{
    startRecording({"GIF", "全屏"});
    // 颜色很多的画面：渐变，加上每个像素都不同的一块。
    QImage frame = FakeRecording::blank();
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x)
            frame.setPixel(x, y,
                           x < 400 ? qRgb(x * 255 / 400, y * 255 / 600, 128) : qRgb(x % 256, y % 256, (x * y) % 256));
    }
    FakeRecording::send(frame, 0);
    // 之后换成另一种颜色很多的画面，两张都要对。
    const QImage second = frame.flipped(Qt::Horizontal);
    FakeRecording::send(second, 100);
    finishRecording("复制");
    QImageReader reader(copiedFile());
    for (const QImage &expected : {frame, second}) {
        const QImage shown = reader.read().convertToFormat(QImage::Format_RGB32);
        QCOMPARE(shown.size(), expected.size());
        // 只有 256 种颜色，每个像素的颜色会差一点，平均不能差太多。
        qint64 error = 0;
        for (int y = 0; y < shown.height(); ++y) {
            for (int x = 0; x < shown.width(); ++x) {
                const QRgb a = shown.pixel(x, y);
                const QRgb b = expected.pixel(x, y);
                error += std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b));
            }
        }
        const qreal average = qreal(error) / (shown.width() * shown.height() * 3);
        QVERIFY2(average < 14, qPrintable(QString::number(average)));
    }
}

void CaptureTest::webmPlaysRecording()
{
    startRecording({"WebM", "电脑声音"});
    constexpr int kFrames = 45;
    for (int i = 0; i < kFrames; ++i) {
        QImage frame = FakeRecording::blank();
        QPainter(&frame).fillRect(i * 10, 100, 80, 80, Qt::red);
        FakeRecording::send(frame, i * 1000 / 30);
        FakeRecording::current->handlers.onSound(QByteArray("\xfc\xff\xfe", 3), i * 20);
    }
    const QSize size = FakeRecording::current->options.size;
    finishRecording("复制");
    QVERIFY(copiedFile().endsWith(".webm"));

    mkvparser::MkvReader reader;
    QCOMPARE(reader.Open(copiedFile().toLocal8Bit().constData()), 0);
    long long position = 0;
    mkvparser::EBMLHeader header;
    QCOMPARE(header.Parse(&reader, position), 0);
    QCOMPARE(header.m_docType, "webm");
    mkvparser::Segment *created = nullptr;
    QCOMPARE(mkvparser::Segment::CreateInstance(&reader, position, created), 0);
    const std::unique_ptr<mkvparser::Segment> segment(created);
    QCOMPARE(segment->Load(), 0);
    QCOMPARE(segment->GetTracks()->GetTracksCount(), 2);
    const auto *video = static_cast<const mkvparser::VideoTrack *>(segment->GetTracks()->GetTrackByIndex(0));
    QCOMPARE(video->GetCodecId(), "V_AV1");
    QCOMPARE(QSize(video->GetWidth(), video->GetHeight()), size);
    const auto *sound = static_cast<const mkvparser::AudioTrack *>(segment->GetTracks()->GetTrackByIndex(1));
    QCOMPARE(sound->GetCodecId(), "A_OPUS");
    QCOMPARE(sound->GetSamplingRate(), 48000);
    QCOMPARE(sound->GetChannels(), 2);
    // 有索引才能拖动进度条。
    QVERIFY(segment->GetCues());
    // 总长到最后一帧显示完，一帧是 1/30 秒。
    QCOMPARE(segment->GetInfo()->GetDuration() / 1000000, 1500);

    QList<int> times;
    int sounds = 0;
    for (const mkvparser::Cluster *cluster = segment->GetFirst(); cluster && !cluster->EOS();
         cluster = segment->GetNext(cluster)) {
        const mkvparser::BlockEntry *entry = nullptr;
        cluster->GetFirst(entry);
        for (; entry && !entry->EOS(); cluster->GetNext(entry, entry)) {
            const mkvparser::Block *block = entry->GetBlock();
            if (block->GetTrackNumber() == sound->GetNumber()) {
                ++sounds;
                continue;
            }
            QCOMPARE(block->IsKey(), times.isEmpty());
            times.append(int(block->GetTime(cluster) / 1000000));
        }
    }
    QCOMPARE(sounds, kFrames);
    QCOMPARE(times.size(), kFrames);
    for (int i = 0; i < kFrames; ++i)
        QCOMPARE(times[i], i * 1000 / 30);
}

void CaptureTest::recordingTimeIsShown()
{
    startRecording();
    QCOMPARE(recordingStatus(), "00:00");
    FakeRecording::send(FakeRecording::blank(), 0);
    FakeRecording::send(FakeRecording::blank(), 65'400);
    QCOMPARE(recordingStatus(), "01:05");
    FakeRecording::send(FakeRecording::blank(), 3'725'000);
    QCOMPARE(recordingStatus(), "1:02:05");
}

void CaptureTest::recordingCanBeCopied()
{
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    finishRecording("复制");
    // 粘贴到聊天软件里就是这个文件，没有另外保存一份。
    QFile file(copiedFile());
    QVERIFY(file.open(QFile::ReadOnly));
    QCOMPARE(file.readAll(), "mp4");
    QCOMPARE(savedRecordings(), QStringList());
    QVERIFY(file.remove());
}

// 点“完成”就保存好了，不用再选位置。
void CaptureTest::recordingIsSaved()
{
    QGuiApplication::clipboard()->setText("原来的内容");
    startRecording();
    // 开始之前就知道会存到哪里。
    const auto buttons = recordingBar()->findChildren<QToolButton *>();
    const auto *button =
        *std::ranges::find_if(buttons, [](const auto *item) { return item->defaultAction()->text() == "完成"; });
    QVERIFY2(button->toolTip().contains(QDir::toNativeSeparators(m_recordingDir)), qPrintable(button->toolTip()));
    FakeRecording::send(FakeRecording::blank(), 0);
    const QString recorded = FakeRecording::current->options.mp4Path;
    finishRecording();
    QCOMPARE(savedRecordings().size(), 1);
    // 名字里有时间。
    const QString name = savedRecordings().first();
    QVERIFY2(QRegularExpression("^录屏 \\d{4}-\\d\\d-\\d\\d \\d\\d\\.\\d\\d\\.\\d\\d\\.mp4$").match(name).hasMatch(),
             qPrintable(name));
    QFile saved(QDir(m_recordingDir).filePath(name));
    QVERIFY(saved.open(QFile::ReadOnly));
    QCOMPARE(saved.readAll(), "mp4");
    QVERIFY(!QFile::exists(recorded));
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");
}

// 设置里的文件夹写不进去时（例如移动硬盘拔掉了），录好的内容不丢，让用户另选位置。
void CaptureTest::recordingIsSavedElsewhereWhenFolderFails()
{
    QVERIFY(QDir(m_recordingDir).removeRecursively());
    QTemporaryDir locked;
    QTemporaryDir directory;
    QFile existing(directory.filePath("录屏.mp4"));
    QVERIFY(existing.open(QFile::WriteOnly));
    existing.write("原来的文件");
    existing.close();

    QStringList warnings;
    const auto closeWarning = [&](QDialog *dialog) {
        auto *box = qobject_cast<QMessageBox *>(dialog);
        warnings.append(box->text() + box->informativeText());
        box->close();
    };
    const auto choose = [](const QString &path) {
        return [path](QDialog *dialog) {
            auto *files = qobject_cast<QFileDialog *>(dialog);
            // 用户同意了替换已有的文件。
            files->setOption(QFileDialog::DontConfirmOverwrite);
            files->findChild<QLineEdit *>("fileNameEdit")->setText(path);
            QMetaObject::invokeMethod(files, "accept");
        };
    };
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    setWritable(locked.path(), false);
    answerDialogs({closeWarning, choose(locked.filePath("录屏.mp4")), closeWarning, choose(existing.fileName())});
    finishRecording();
    setWritable(locked.path(), true);
    QCOMPARE(warnings.size(), 2);
    QVERIFY2(warnings[0].startsWith("无法保存录屏") && warnings[0].contains(QDir::toNativeSeparators(m_recordingDir)),
             qPrintable(warnings[0]));
    QVERIFY2(warnings[1].contains(QDir::toNativeSeparators(locked.path())), qPrintable(warnings[1]));
    QVERIFY(existing.open(QFile::ReadOnly));
    QCOMPARE(existing.readAll(), "mp4");

    // 取消就不保存了。
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    answerDialogs({closeWarning, [](QDialog *dialog) { dialog->reject(); }});
    finishRecording();
    QCOMPARE(warnings.size(), 3);
}

void CaptureTest::recordingFolderCanBeChanged()
{
    const auto shownFolder = [this] { return m_settings->findChild<QLabel *>("recordingDirectory")->toolTip(); };
    // 没有选过时是系统的“影片”文件夹。
    QSettings().remove("recording/directory");
    openSettingsPage("录屏");
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)));

    const auto change = [this](const std::function<void(QFileDialog *)> &answer) {
        answerDialogs({[&](QDialog *dialog) { answer(qobject_cast<QFileDialog *>(dialog)); }});
        clickPushButton(m_settings.get(), "更改…");
    };
    const QString before = shownFolder();
    change([](QFileDialog *dialog) { dialog->reject(); });
    QCOMPARE(shownFolder(), before);
    QTemporaryDir directory;
    change([&](QFileDialog *dialog) {
        dialog->setDirectory(directory.path());
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(directory.path()));
    // 名字再长也不会把按钮挤出去，看得到开头和结尾。
    const auto *label = m_settings->findChild<QLabel *>("recordingDirectory");
    QVERIFY(label->fontMetrics().horizontalAdvance(label->text()) <= label->width());
    openSettingsPage("录屏");
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(directory.path()));

    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    finishRecording();
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files).size(), 1);
}

void CaptureTest::recordingCanBeDiscarded()
{
    startRecording({"WebM"});
    FakeRecording::send(FakeRecording::blank(), 0);
    const QDir directory(QDir::temp().filePath("Stasis"));
    const QStringList files = directory.entryList({"*.webm"}, QDir::Files, QDir::Time);
    QVERIFY(!files.isEmpty());
    finishRecording("放弃");
    QVERIFY(!directory.exists(files.first()));
    QCOMPARE(savedRecordings(), QStringList());
}

// 菜单栏图标只在录制时变化，由 Application 按这个信号更换。
void CaptureTest::menuBarIconShowsRecording()
{
    for (const QString &button : {"完成", "复制", "放弃"}) {
        openRecorder();
        QSignalSpy changes(m_session.get(), &CaptureSession::recordingChanged);
        clickButton(recordingBar(), "开始录制");
        QCOMPARE(changes, QList<QVariantList>{{true}});
        finishRecording(button);
        QCOMPARE(changes, (QList<QVariantList>{{true}, {false}}));
    }
}

void CaptureTest::interruptedRecordingIsKept()
{
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QString detail;
    answerDialogs({[&](QDialog *dialog) {
        auto *box = qobject_cast<QMessageBox *>(dialog);
        detail = box->text() + box->informativeText();
        box->close();
    }});
    FakeRecording::current->handlers.onStopped("用户停止了录制");
    QVERIFY(finished.wait());
    // 说明为什么停了，录好的部分存在哪里。
    QCOMPARE(savedRecordings().size(), 1);
    QVERIFY2(detail.startsWith("录制中断") && detail.contains("用户停止了录制")
                 && detail.contains(QDir::toNativeSeparators(QDir(m_recordingDir).filePath(savedRecordings().first()))),
             qPrintable(detail));
}

void CaptureTest::failedRecordingIsReported_data()
{
    QTest::addColumn<QString>("format");
    // 界面上写的原因。
    QTest::addColumn<QString>("reason");
    QTest::newRow("系统报告错误") << "MP4" << "没有录到画面";
    // 系统说明了为什么停止时用它的，比“没有录到画面”有用。
    QTest::newRow("一开始就被停止") << "MP4" << "没有录屏权限";
    QTest::newRow("GIF 写不进去") << "GIF" << "没能写入文件";
    QTest::newRow("WebM 写不进去") << "WebM" << "没能写入文件";
}

void CaptureTest::failedRecordingIsReported()
{
    QFETCH(QString, format);
    QFETCH(QString, reason);
    const QString directory = QDir::temp().filePath("Stasis");
    QDir().mkpath(directory);
    if (format != "MP4")
        setWritable(directory, false);
    startRecording({format});
    setWritable(directory, true);
    FakeRecording::send(FakeRecording::blank(), 0);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    if (format == "MP4")
        FakeRecording::error = "没有录到画面";
    QString detail;
    QTimer::singleShot(100, this, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        detail = box->text() + box->informativeText();
        box->close();
    });
    if (reason == "没有录屏权限")
        FakeRecording::current->handlers.onStopped(reason);
    else
        clickButton(recordingBar(), "完成");
    QVERIFY(finished.wait());
    QVERIFY2(detail.startsWith("录屏失败") && detail.contains(reason), qPrintable(detail));
}

void CaptureTest::recordingReturnsToPreviousApp()
{
    openRecorder();
    // 开始后把前台还给用户的程序，才能马上操作它。
    frontLeft = false;
    clickButton(recordingBar(), "开始录制");
    QVERIFY(frontLeft);
    FakeRecording::send(FakeRecording::blank(), 0);
    // 录制时用户可能换了程序，录完要重新记下现在用的是哪个，结束后回到它。
    appActivated = false;
    previousAppRestored = false;
    finishRecording();
    QVERIFY(appActivated);
    QVERIFY(previousAppRestored);

    // 录制前后点别的按钮离开时也一样。
    for (const bool recording : {false, true}) {
        openRecorder();
        if (recording)
            clickButton(recordingBar(), "开始录制");
        appActivated = false;
        previousAppRestored = false;
        clickButton(recordingBar(), recording ? "放弃" : "退出截图");
        QVERIFY(appActivated);
        QVERIFY(previousAppRestored);
    }
}

void CaptureTest::recordingOptionsAreRemembered()
{
    keyPressesAllowed = true;
    microphoneAllowed = true;
    openRecorder();
    for (const QString &on : {"选区", "MP4", "水波纹"})
        QVERIFY2(isRecordingOptionOn(on), qPrintable(on));
    for (const QString &off : {"全屏", "WebM", "GIF", "电脑声音", "麦克风", "凹陷", "按键"})
        QVERIFY2(!isRecordingOptionOn(off), qPrintable(off));

    openRecorder({"全屏", "WebM", "电脑声音", "麦克风", "凹陷", "按键"});
    openRecorder();
    // 全屏除外，每次先按框选的范围。
    for (const QString &on : {"选区", "WebM", "电脑声音", "麦克风", "凹陷", "按键"})
        QVERIFY2(isRecordingOptionOn(on), qPrintable(on));
    openRecorder({"凹陷"});
    openRecorder();
    QVERIFY(!isRecordingOptionOn("水波纹"));
    QVERIFY(!isRecordingOptionOn("凹陷"));

    // 权限被收回后不再选中。
    keyPressesAllowed = false;
    microphoneAllowed = false;
    openRecorder();
    QVERIFY(!isRecordingOptionOn("麦克风"));
    QVERIFY(!isRecordingOptionOn("按键"));
}

void CaptureTest::recordingStartsFromLongCapture()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 200});
    clickButton(scrollToolbar(), "录屏");
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeStream::current);
    QVERIFY(!m_overlay->isVisible());
    clickButton(recordingBar(), "开始录制");
    QCOMPARE(FakeRecording::current->options.area, QRectF(kSelection));
}

void CaptureTest::pinAppearsInPlace_data()
{
    QTest::addColumn<bool>("middleClick");
    QTest::newRow("工具栏的按钮") << false;
    QTest::newRow("鼠标中键") << true;
}

void CaptureTest::pinAppearsInPlace()
{
    QFETCH(bool, middleClick);
    openWithSelection(gradientFrame());
    // 选了标注工具时也能固定，画好的标注一起固定。
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 200}, {420, 260});
    const QImage expected = exported();
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    if (middleClick)
        QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, {300, 150});
    else
        clickButton(toolbar(), "固定在屏幕");
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(previousAppRestored);
    QVERIFY(QGuiApplication::clipboard()->image().isNull());
    // 截图界面销毁以后贴图还在，位置、大小和内容都和选区一样。
    m_session.reset();
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    QVERIFY(pin->isVisible());
    QCOMPARE(pin->geometry(), kSelection);
    QCOMPARE(difference(shownPin(pin), expected), "");

    // 可以同时有多张贴图。
    PinnedImage *second = pinSelection(plainFrame({}), QRect(20, 30, 100, 60));
    QCOMPARE(pins().size(), 2);
    QCOMPARE(second->geometry(), QRect(20, 30, 100, 60));
    QCOMPARE(pin->geometry(), kSelection);
}

// 没有选区，或者点在工具栏上时，中键没有作用。
void CaptureTest::middleClickPinsOnlySelection()
{
    QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, toolbar()->geometry().topLeft() + QPoint(2, 2));
    QVERIFY(m_overlay->isVisible());
    open({plainFrame()});
    QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, {300, 200});
    QVERIFY(m_overlay->isVisible());
    QVERIFY(pins().isEmpty());
}

void CaptureTest::longCaptureCanBePinned_data()
{
    QTest::addColumn<int>("way");
    QTest::newRow("滚动时点按钮") << 0;
    QTest::newRow("滚动时按中键") << 1;
    QTest::newRow("停下来以后按中键") << 2;
}

void CaptureTest::longCaptureCanBePinned()
{
    QFETCH(int, way);
    // 还没有开始滚动时，其他程序里的中键和截图无关。
    QVERIFY(!FakeOutsideClicks::current);
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 1700});
    // 滚动时鼠标直接操作下面的网页，截图的窗口收不到点击。在别的屏幕上按中键没有作用。
    FakeOutsideClicks::press(Qt::MiddleButton, {kScreenSize.width() + 10, 200});
    QVERIFY(scrollToolbar());
    QVERIFY(pins().isEmpty());
    if (way == 0) {
        clickButton(scrollToolbar(), "固定在屏幕");
    } else if (way == 1) {
        FakeOutsideClicks::press(Qt::MiddleButton, {300, 200});
        QVERIFY(!FakeOutsideClicks::reachedPage);
    } else {
        clickButton(scrollToolbar(), "长截图");
        QVERIFY(!FakeOutsideClicks::current);
        QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, {300, 200});
    }
    QVERIFY(!FakeOutsideClicks::current);
    QVERIFY(!scrollToolbar());
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    // 长图比屏幕高，缩小到整张都在屏幕里，比例不变。复制出来的仍然是原来的像素。
    QCOMPARE(pin->geometry(), QRect(kSelection.x(), 0, qRound(500 * 600 / 1150.0), 600));
    QCOMPARE(difference(copiedPin(pin), page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1700))), "");
}

void CaptureTest::pinCanBeResized_data()
{
    QTest::addColumn<QPoint>("from");
    QTest::addColumn<QPoint>("offset");
    QTest::addColumn<QRect>("expected");
    QTest::addColumn<Qt::CursorShape>("cursor");
    // 贴图是 (300, 200) 处的 200×100。放大到 1.5 倍，拖动的边或角对面的位置不变。
    const QPoint middle(100, 50);
    QTest::newRow("左上角") << QPoint(1, 1) << QPoint(-100, -50) << QRect(200, 150, 300, 150) << Qt::SizeFDiagCursor;
    QTest::newRow("右上角") << QPoint(198, 1) << QPoint(100, -50) << QRect(300, 150, 300, 150) << Qt::SizeBDiagCursor;
    QTest::newRow("左下角") << QPoint(1, 98) << QPoint(-100, 50) << QRect(200, 200, 300, 150) << Qt::SizeBDiagCursor;
    QTest::newRow("右下角") << QPoint(198, 98) << QPoint(100, 50) << QRect(300, 200, 300, 150) << Qt::SizeFDiagCursor;
    QTest::newRow("左边") << QPoint(1, middle.y()) << QPoint(-100, 0) << QRect(200, 175, 300, 150) << Qt::SizeHorCursor;
    QTest::newRow("右边") << QPoint(198, middle.y()) << QPoint(100, 0) << QRect(300, 175, 300, 150)
                          << Qt::SizeHorCursor;
    QTest::newRow("上边") << QPoint(middle.x(), 1) << QPoint(0, -50) << QRect(250, 150, 300, 150) << Qt::SizeVerCursor;
    QTest::newRow("下边") << QPoint(middle.x(), 98) << QPoint(0, 50) << QRect(250, 200, 300, 150) << Qt::SizeVerCursor;
}

void CaptureTest::pinCanBeResized()
{
    QFETCH(QPoint, from);
    QFETCH(QPoint, offset);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    PinnedImage *pin = pinSelection(gradientFrame(), QRect(300, 200, 200, 100));
    const QImage image = copiedPin(pin);
    hover(pin, from);
    QCOMPARE(pin->cursor().shape(), cursor);
    dragPin(pin, from, offset);
    QCOMPARE(pin->geometry(), expected);
    // 画面铺满新的大小。
    QCOMPARE(shownPin(pin).pixel(0, 0), image.pixel(0, 0));
    QCOMPARE(shownPin(pin).pixel(599, 299), image.pixel(399, 199));
    // 只改变显示的大小，图片的像素不变。拖回原来的大小后，显示也和原来一样。
    QCOMPARE(copiedPin(pin), image);
    dragPin(pin, from + QPoint(from.x() > 150 ? 100 : 0, from.y() > 75 ? 50 : 0), -offset);
    QCOMPARE(pin->size(), QSize(200, 100));
    QCOMPARE(difference(shownPin(pin), image), "");
}

void CaptureTest::pinIsSharpAtFractionalScale_data()
{
    QTest::addColumn<qreal>("scale");
    for (const int percent : {125, 150, 175})
        QTest::addRow("%d%%", percent) << percent / 100.0;
}

// 显示比例带小数时，窗口的大小取整后可能比图片多或少一个像素。图片仍然一个像素对一个像素地显示，不会发虚。
void CaptureTest::pinIsSharpAtFractionalScale()
{
    QFETCH(qreal, scale);
    platform::ScreenFrame frame = gradientFrame();
    frame.image = frame.image.copy({QPoint(), (QSizeF(kScreenSize) * scale).toSize()});
    frame.image.setDevicePixelRatio(scale);
    PinnedImage *pin = pinSelection(frame, QRect(101, 83, 233, 177));
    const QImage image = copiedPin(pin);

    QImage shown((QSizeF(pin->size()) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    shown.setDevicePixelRatio(scale);
    pin->render(&shown);
    const QRect common = shown.rect() & image.rect();
    QCOMPARE(difference(shown.copy(common), image.copy(common)), "");
}

void CaptureTest::pinFollowsWindowMovedBySystem_data()
{
    QTest::addColumn<bool>("annotating");
    QTest::newRow("平时") << false;
    QTest::newRow("标注时") << true;
}

// 改显示缩放或拔掉显示器时，系统会移动贴图的窗口，改变它的大小。
void CaptureTest::pinFollowsWindowMovedBySystem()
{
    QFETCH(bool, annotating);
    const QRect before(300, 200, 200, 100);
    PinnedImage *pin = pinSelection(gradientFrame(), before);
    const QImage image = copiedPin(pin);
    if (annotating)
        annotatePin(pin);
    const QRect window = pin->geometry();
    const QPoint moved(10, 50);
    pin->windowHandle()->setGeometry({moved, window.size() * 2});
    // 图片跟着窗口放大，仍然全部看得见。
    const QRect place(moved + (before.topLeft() - window.topLeft()) * 2, before.size() * 2);
    const QImage larger = image.scaled(place.size() * kScale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const auto shown = [&] {
        return shownPin(pin).copy({(place.topLeft() - pin->pos()) * kScale, place.size() * kScale});
    };
    QTRY_COMPARE_WITH_TIMEOUT(difference(shown(), larger), "", 500);
    if (annotating) {
        // 工具栏重新放好，标注画在鼠标的位置。
        QVERIFY(toolbar()->isVisible());
        QVERIFY(pin->rect().contains(toolbar()->geometry()));
        clickButton(toolbar(), "矩形");
        const QPoint start = place.topLeft() - pin->pos();
        drag(pin, start + QPoint(100, 50), start + QPoint(300, 150));
        QRect drawn;
        for (const QPoint &pixel : changedPixels(image, copiedPin(pin)))
            drawn |= QRect(pixel, QSize(1, 1));
        QCOMPARE(drawn, QRect(100, 50, 200, 100));
        return;
    }
    QCOMPARE(pin->geometry(), place);
    dragPin(pin, {200, 100}, {30, 20});
    QCOMPARE(pin->geometry(), place.translated(30, 20));
}

void CaptureTest::pinSizeIsLimited()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    // 缩到最小时仍然找得到，也拖得动。
    dragPin(pin, {199, 99}, {-1000, -1000});
    QCOMPARE(pin->geometry(), QRect(300, 200, 48, 24));
    dragPin(pin, {24, 12}, {10, 10});
    QCOMPARE(pin->geometry(), QRect(310, 210, 48, 24));
    // 再大系统就显示不了了。
    dragPin(pin, {47, 23}, {100000, 0});
    QCOMPARE(pin->size(), QSize(8192, 4096));

    // 本来就比最小的还小时，保持原来的大小，也拖得动。
    PinnedImage *thin = pinSelection(plainFrame(), QRect(100, 100, 200, 10));
    dragPin(thin, {199, 5}, {-150, 0});
    QCOMPARE(thin->geometry(), QRect(100, 100, 200, 10));
    dragPin(thin, {100, 5}, {0, 40});
    QCOMPARE(thin->geometry(), QRect(100, 140, 200, 10));
}

void CaptureTest::pinCanBeMoved()
{
    PinnedImage *pin = pinSelection(gradientFrame());
    const QImage image = shownPin(pin);
    hover(pin, {250, 150});
    QCOMPARE(pin->cursor().shape(), Qt::ArrowCursor);
    // 可以移出屏幕一部分，大小和内容不变。
    dragPin(pin, {250, 150}, {-200, 90});
    QCOMPARE(pin->geometry(), kSelection.translated(-200, 90));
    QCOMPARE(difference(shownPin(pin), image), "");
    // 松开以后，移动鼠标不再拖动它。其他键也不会拖动。
    hover(pin, {100, 100});
    QTest::mousePress(pin, Qt::MiddleButton, {}, {250, 150});
    QTest::mouseEvent(QTest::MouseMove, pin, Qt::MiddleButton, {}, {280, 180});
    QTest::mouseRelease(pin, Qt::MiddleButton, {}, {280, 180});
    QCOMPARE(pin->geometry(), kSelection.translated(-200, 90));
}

void CaptureTest::pinFollowsMouseAcrossScreens_data()
{
    QTest::addColumn<bool>("toSecond");
    QTest::addColumn<int>("grab");
    // grab 是抓在宽度的百分之几。靠边时，鼠标和贴图的中心在不同的时候越过边界。
    for (const int grab : {10, 50, 90}) {
        QTest::addRow("往 200%% 的屏幕拖，抓在 %d%%", grab) << true << grab;
        QTest::addRow("往 100%% 的屏幕拖，抓在 %d%%", grab) << false << grab;
    }
}

// 两块屏幕的缩放不同时，贴图换到另一块屏幕会变大或变小，但是一直在鼠标下面。
void CaptureTest::pinFollowsMouseAcrossScreens()
{
    QFETCH(bool, toSecond);
    QFETCH(int, grab);
    const SecondScreen second;
    const QRect selection(200, 100, 300, 150);
    PinnedImage *pin = pinSelection(plainFrame(toSecond ? QPoint() : QPoint(SecondScreen::kLeft, 0)), selection);
    QCOMPARE(SecondScreen::place(pin).size(), selection.size() * (toSecond ? 1 : 2));
    // 鼠标在贴图里的位置，单位是贴图宽和高的百分之一。
    const auto grabbed = [&](const QPoint &mouse) {
        const QRect place = SecondScreen::place(pin);
        return QPoint(qRound(100.0 * (mouse.x() - place.x()) / place.width()),
                      qRound(100.0 * (mouse.y() - place.y()) / place.height()));
    };
    const QRect before = SecondScreen::place(pin);
    const QPoint from = before.topLeft() + QPoint(before.width() * grab / 100, before.height() * 40 / 100);
    const QPoint to(toSecond ? 1600 : 300, 260);
    SecondScreen::moveMouse(pin, from, QEvent::MouseButtonPress);
    int switches = 0;
    constexpr int kSteps = 200;
    for (int step = 1; step <= kSteps; ++step) {
        const QScreen *screen = pin->screen();
        const QPoint mouse = from + (to - from) * step / kSteps;
        // 真正的鼠标每秒移动几百次，换屏幕后马上会有下一次移动。
        for (int i = 0; i < 2; ++i)
            SecondScreen::moveMouse(pin, mouse);
        switches += pin->screen() != screen;
        QVERIFY2(QRect(0, 0, 101, 101).contains(grabbed(mouse)), qPrintable(QString::number(step)));
        QVERIFY(std::abs(grabbed(mouse).y() - 40) <= 1);
        // 抓在右边时，有一段路贴图放在哪块屏幕上，中心都会落到另一块，要等鼠标再走远一点才换过去。
        if (grab <= 50)
            QVERIFY(std::abs(grabbed(mouse).x() - grab) <= 1);
    }
    SecondScreen::moveMouse(pin, to, QEvent::MouseButtonRelease);
    // 只换一次，不来回跳。
    QCOMPARE(switches, 1);
    QCOMPARE(SecondScreen::place(pin).size(), selection.size() * (toSecond ? 2 : 1));
    QVERIFY(std::abs(grabbed(to).x() - grab) <= 1);
}

// 贴图还在原来的屏幕，拖着的边已经到了另一块缩放不同的屏幕上。
void CaptureTest::pinEdgeFollowsMouseAcrossScreens()
{
    const SecondScreen second;
    PinnedImage *pin = pinSelection(plainFrame(), QRect(400, 100, 300, 150));
    const QPoint mouse(SecondScreen::kLeft + 100, 180);
    SecondScreen::moveMouse(pin, {699, 180}, QEvent::MouseButtonPress);
    SecondScreen::moveMouse(pin, mouse);
    SecondScreen::moveMouse(pin, mouse, QEvent::MouseButtonRelease);
    QCOMPARE(SecondScreen::place(pin).right(), mouse.x());
}

void CaptureTest::wheelChangesPinOpacity()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const auto percent = [&] { return qRound(pin->windowOpacity() * 100); };
    const auto wheel = [&](int pixels, int angle, Qt::ScrollPhase phase) {
        const QPointF pos = pin->rect().center();
        QWheelEvent event(pos, pin->mapToGlobal(pos), {0, pixels}, {0, angle}, Qt::NoButton, Qt::NoModifier, phase,
                          false);
        QApplication::sendEvent(pin, &event);
    };
    QCOMPARE(percent(), 100);
    // 逐格往下滚，最低停在 10%，再往上滚能回到完全不透明。
    for (int expected = 95; expected >= 10; expected -= 5) {
        wheel(0, -120, Qt::NoScrollPhase);
        QCOMPARE(percent(), expected);
    }
    wheel(0, -1200, Qt::NoScrollPhase);
    QCOMPARE(percent(), 10);
    QVERIFY(pin->isVisible());
    wheel(0, 120, Qt::NoScrollPhase);
    QCOMPARE(percent(), 15);
    wheel(0, 12000, Qt::NoScrollPhase);
    QCOMPARE(percent(), 100);
    // 触摸板按滑动的距离算，松开手指后的惯性不算。
    wheel(-40, -320, Qt::ScrollUpdate);
    QCOMPARE(percent(), 80);
    wheel(-40, -320, Qt::ScrollMomentum);
    QCOMPARE(percent(), 80);
}

// 调不透明度时，贴图左上角显示现在的数值，停下几秒后消失。
void CaptureTest::opacityIsShownWhileScrolling()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const auto wheel = [&](int angle) {
        const QPointF pos = pin->rect().center();
        QWheelEvent event(pos, pin->mapToGlobal(pos), {}, {0, angle}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                          false);
        QApplication::sendEvent(pin, &event);
    };
    const auto *label = pin->findChild<QLabel *>("opacity");
    QVERIFY(label);
    QVERIFY(!label->isVisible());
    wheel(-1200);
    QVERIFY(label->isVisible());
    QCOMPARE(label->text(), "不透明度：50%");
    // 贴图很透明时，数值仍然看得清，也不挡住对贴图的操作。
    wheel(-1200);
    QCOMPARE(label->text(), "不透明度：10%");
    QCOMPARE(qRound(pin->windowOpacity() * 100), 10);
    QCOMPARE(label->window()->windowOpacity(), 1.0);
    QVERIFY(label->window()->windowFlags().testFlag(Qt::WindowTransparentForInput));
    const auto inCorner = [&](const QPoint &corner) {
        return QRect(corner, QSize(12, 12)).contains(onScreen(label).topLeft());
    };
    QVERIFY(inCorner(pin->geometry().topLeft()));
    // 贴图移动时跟着走。左上角在屏幕外时，留在看得见的部分里。
    dragPin(pin, {250, 150}, {40, 30});
    QVERIFY(label->isVisible());
    QVERIFY(inCorner(pin->geometry().topLeft()));
    dragPin(pin, {250, 150}, {-240, 0});
    QVERIFY(pin->x() < 0);
    QVERIFY(inCorner({0, pin->y()}));
    QTRY_VERIFY_WITH_TIMEOUT(!label->isVisible(), 4000);
    // 标注时贴图完全不透明，不再显示之前的数值。
    wheel(120);
    QVERIFY(label->isVisible());
    annotatePin(pin);
    QVERIFY(!label->isVisible());
}

// 标注时双击不关闭贴图，右键菜单里可以退出标注。
void CaptureTest::annotatingCanBeLeftFromMenu()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const QImage blank = copiedPin(pin);
    annotatePin(pin);
    clickAndType({250, 200}, "文字");
    choosePinMenu(pin, "完成标注");
    QVERIFY(!toolbar()->isVisible());
    QCOMPARE(pin->geometry(), kSelection);
    QVERIFY(copiedPin(pin) != blank);
    // 退出以后，双击又能关闭贴图。
    const QPointer<PinnedImage> closed = pin;
    QTest::mouseDClick(pin, Qt::LeftButton, {}, pin->rect().center());
    QTRY_VERIFY(!closed);
}

void CaptureTest::pinMenuCopiesAndSaves()
{
    PinnedImage *pin = pinSelection(gradientFrame());
    const QImage image = m_overlay->selectedImage();
    // 不透明度和显示的大小不影响复制和保存的图片。
    pin->setWindowOpacity(0.5);
    dragPin(pin, {499, 299}, {-250, -150});
    QCOMPARE(copiedPin(pin), image);

    QTemporaryDir directory;
    const QString path = directory.filePath("贴图.png");
    previousAppRestored = false;
    QTimer::singleShot(0, this, [&] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    choosePinMenu(pin, "保存图片…");
    QVERIFY(QTest::qWaitFor([&] { return previousAppRestored; }));
    QImage saved = QImage(path).convertToFormat(image.format());
    saved.setDevicePixelRatio(kScale);
    QCOMPARE(saved, image);
    QCOMPARE(saved.dotsPerMeterX(), image.dotsPerMeterX());
    QVERIFY(pin->isVisible());
}

void CaptureTest::pinCanBeFlippedAndRotated()
{
    const QRect selection(300, 200, 200, 101);
    PinnedImage *pin = pinSelection(gradientFrame(), selection);
    const QImage image = copiedPin(pin);
    const int right = image.width() - 1;
    const int bottom = image.height() - 1;
    // 每个像素都要到它该去的地方，图片的缩放比例、DPI 和色彩空间不变。
    const auto matches = [&](const std::function<QPoint(int x, int y)> &source) {
        const QImage result = copiedPin(pin);
        if (result.devicePixelRatio() != kScale || result.dotsPerMeterX() != image.dotsPerMeterX()
            || result.colorSpace() != image.colorSpace() || !difference(shownPin(pin), result).isEmpty())
            return false;
        for (int y = 0; y < result.height(); ++y) {
            for (int x = 0; x < result.width(); ++x) {
                if (result.pixel(x, y) != image.pixel(source(x, y)))
                    return false;
            }
        }
        return true;
    };

    choosePinMenu(pin, "水平翻转");
    QCOMPARE(pin->geometry(), selection);
    QVERIFY(matches([&](int x, int y) { return QPoint(right - x, y); }));
    choosePinMenu(pin, "水平翻转");
    choosePinMenu(pin, "垂直翻转");
    QVERIFY(matches([&](int x, int y) { return QPoint(x, bottom - y); }));
    choosePinMenu(pin, "垂直翻转");

    // 绕中心旋转，宽和高互换。
    const QRect turned(349, 151, 101, 200);
    choosePinMenu(pin, "向左旋转 90°");
    QCOMPARE(pin->geometry(), turned);
    QVERIFY(matches([&](int x, int y) { return QPoint(right - y, x); }));
    choosePinMenu(pin, "向右旋转 90°");
    QCOMPARE(pin->geometry(), selection);
    QCOMPARE(copiedPin(pin), image);
    choosePinMenu(pin, "向右旋转 90°");
    QCOMPARE(pin->geometry(), turned);
    QVERIFY(matches([&](int x, int y) { return QPoint(y, bottom - x); }));
    // 一直往一个方向转，转满一圈后回到原样。
    for (int i = 0; i < 3; ++i)
        choosePinMenu(pin, "向右旋转 90°");
    QCOMPARE(pin->geometry(), selection);
    QCOMPARE(copiedPin(pin), image);
}

void CaptureTest::doubleClickClosesPin()
{
    PinnedImage *first = pinSelection(plainFrame());
    PinnedImage *second = pinSelection(plainFrame(), QRect(10, 10, 80, 60));
    // 双击右键、中键不关闭。
    QTest::mouseDClick(first, Qt::RightButton, {}, {200, 100});
    QTest::mouseRelease(first, Qt::RightButton, {}, {200, 100});
    QVERIFY(first->isVisible());
    QTest::mouseClick(first, Qt::LeftButton, {}, {200, 100});
    QVERIFY(first->isVisible());
    doubleClick(first, {200, 100});
    QVERIFY(QTest::qWaitFor([&] { return pins().size() == 1; }));
    QCOMPARE(pins().first(), second);
}

// 先复制，去做别的事，之后再固定在屏幕上。
void CaptureTest::copiedScreenshotCanBePinnedLater()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 200}, {420, 260});
    const QImage expected = exported();
    clickButton(toolbar(), "复制");
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(hasCopiedScreenshot());
    QVERIFY(pins().isEmpty());
    // 中间又复制了别的内容，固定的仍然是截图，剪贴板不变。
    QGuiApplication::clipboard()->setText("别的内容");
    pinCopiedScreenshot();
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    QVERIFY(pin->isVisible());
    QCOMPARE(pin->geometry(), kSelection);
    QCOMPARE(difference(shownPin(pin), expected), "");
    QCOMPARE(QGuiApplication::clipboard()->text(), "别的内容");

    // 已经固定着时，再按一次不会在同一个位置多叠一张。
    pinCopiedScreenshot();
    QCOMPARE(pins(), QList{pin});
    // 关掉以后可以再固定。
    doubleClick(pin, {200, 100});
    QVERIFY(QTest::qWaitFor([&] { return pins().isEmpty(); }));
    pinCopiedScreenshot();
    QCOMPARE(pins().size(), 1);
    pin = pins().first();
    QCOMPARE(pin->geometry(), kSelection);

    // 又复制了一张，之后固定的是新的，原来那张还在。
    const QRect selection(20, 30, 100, 60);
    open({plainFrame()});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    pinCopiedScreenshot();
    QCOMPARE(pins().size(), 2);
    QVERIFY(std::ranges::any_of(pins(), [&](const PinnedImage *other) { return other->geometry() == selection; }));
    QCOMPARE(pin->geometry(), kSelection);
}

void CaptureTest::copiedPinCanBePinnedAgain()
{
    PinnedImage *pin = pinSelection(gradientFrame(), QRect(300, 200, 200, 100));
    // 有一部分移到屏幕外面。
    dragPin(pin, {100, 50}, {-360, -20});
    QCOMPARE(pin->pos(), QPoint(-60, 180));
    const QImage image = copiedPin(pin);
    // 它自己还在屏幕上，不用再固定一张。
    pinCopiedScreenshot();
    QCOMPARE(pins(), QList{pin});
    doubleClick(pin, {100, 50});
    QVERIFY(QTest::qWaitFor([&] { return pins().isEmpty(); }));
    pinCopiedScreenshot();
    QCOMPARE(pins().size(), 1);
    // 整张都在屏幕里。
    QCOMPARE(pins().first()->geometry(), QRect(0, 180, 200, 100));
    QCOMPARE(copiedPin(pins().first()), image);
}

void CaptureTest::copiedScreenshotOutlivesItsScreen()
{
    // 复制以后，截图所在的显示器断开了。
    open({plainFrame({5000, 0})});
    drag(m_overlay, {100, 100}, {300, 200});
    QTest::keyClick(m_overlay, Qt::Key_Return);
    pinCopiedScreenshot();
    QCOMPARE(pins().size(), 1);
    QCOMPARE(pins().first()->size(), QSize(200, 100));
    QVERIFY(QGuiApplication::primaryScreen()->geometry().contains(pins().first()->geometry()));
}

// 贴图和截图用同一套标注工具，在同样的地方画出来的结果一样。
void CaptureTest::pinCanBeAnnotated()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    const auto open = [&] {
        QVERIFY2(openTool(spec), "工具栏里打不开这个工具");
        variantButtons()[variant]->click();
    };
    const auto annotate = [&] { draw(spec, {200, 200}, {420, 260}); };
    openWithSelection(gradientFrame());
    const QImage blank = exported();
    open();
    annotate();
    const QImage expected = exported();

    PinnedImage *pin = pinSelection(gradientFrame());
    pin->setWindowOpacity(0.3);
    annotatePin(pin);
    // 标注时贴图留在原处，完全不透明，工具栏在它下方。
    const QRect pixels(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    QCOMPARE(difference(shown().copy(pixels), gradientFrame().image.copy(pixels)), "");
    QCOMPARE(qRound(pin->windowOpacity() * 100), 100);
    QVERIFY(onScreen(toolbar()).top() > kSelection.bottom());
    QVERIFY(pin->rect().contains(toolbar()->geometry()));
    open();
    QVERIFY(pin->rect().contains(propertyBar()->geometry()));
    QVERIFY2(repaintsEverythingChangedBy(annotate), "有残影");

    keyboardReleased = false;
    clickButton(toolbar(), "完成标注");
    QVERIFY(!toolbar()->isVisible());
    QVERIFY(keyboardReleased);
    QCOMPARE(pin->geometry(), kSelection);
    QVERIFY(pin->mask().isEmpty());
    QCOMPARE(qRound(pin->windowOpacity() * 100), 30);
    const QImage annotated = copiedPin(pin);
    QVERIFY(looksSame(shownPin(pin), annotated));
    QCOMPARE(annotated.dotsPerMeterX(), blank.dotsPerMeterX());
    // 马赛克的方格从各自的左上角铺起，颜色也是随机取的，只比较遮住的范围。
    if (spec.tool == Tool::Mosaic) {
        const QRect covered(QPoint(100, 120) * kScale, QSize(220, 60) * kScale);
        for (const QPoint &pixel : changedPixels(blank, annotated))
            QVERIFY(covered.contains(pixel));
        QVERIFY(changedPixels(blank, annotated).size() > covered.width() * covered.height() * 9 / 10);
    } else {
        QVERIFY(looksSame(annotated, expected));
    }
}

// 再次打开标注时，之前画的还能选中、修改和删除。
void CaptureTest::pinAnnotationsCanBeEditedAgain()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const QImage blank = copiedPin(pin);
    annotatePin(pin);
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), {200, 200}, {300, 260});
    QTest::keyClick(m_view, Qt::Key_Escape);
    QVERIFY(copiedPin(pin) != blank);

    // 不在标注时，画好的标注是图片的一部分，按住它拖动的是整张贴图。标注留在原来的内容上。
    hover(pin, {150, 150});
    QCOMPARE(pin->cursor().shape(), Qt::ArrowCursor);
    const QImage drawn = copiedPin(pin);
    dragPin(pin, {150, 150}, {40, 30});
    QCOMPARE(pin->geometry(), kSelection.translated(40, 30));
    QCOMPARE(copiedPin(pin), drawn);
    annotatePin(pin);
    clickView({290, 260});
    QTest::keyClick(m_view, Qt::Key_Backspace);
    QTest::keyClick(m_view, Qt::Key_Return);
    QCOMPARE(difference(copiedPin(pin), blank), "");

    // 写了一半的文字，完成时保留下来。
    annotatePin(pin);
    clickAndType({250, 200}, "文字");
    clickButton(toolbar(), "完成标注");
    QVERIFY(copiedPin(pin) != blank);
}

// 缩放过的贴图，标注画在鼠标的位置，粗细和屏幕上看到的一样，图片保持原来的像素。
void CaptureTest::resizedPinCanBeAnnotated()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(100, 100, 400, 201));
    dragPin(pin, {399, 100}, {-200, 0});
    QCOMPARE(pin->size(), QSize(200, 101));
    const QRect place = pin->geometry();
    const QImage before = copiedPin(pin);

    annotatePin(pin);
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), place.topLeft() + QPoint(100, 40), place.topLeft() + QPoint(150, 80));
    QTest::keyClick(m_view, Qt::Key_Escape);
    const QImage after = copiedPin(pin);
    QCOMPARE(after.size(), QSize(800, 402));
    QCOMPARE(after.devicePixelRatio(), kScale);
    QCOMPARE(pin->geometry(), place);
    QRect changed;
    for (const QPoint &pixel : changedPixels(before, after))
        changed |= QRect(pixel, QSize(1, 1));
    // 显示的 1 个逻辑像素对应图片的 4 个像素。
    const QRect expected(400, 160, 200, 160);
    QVERIFY(expected.adjusted(-4, -4, 4, 4).contains(changed));
    QVERIFY(changed.contains(expected.adjusted(4, 4, -4, -4)));

    // 缩得很小时，噪点色块仍然能完整遮住内容。选了工具后，从图片的边上也能开始画。
    dragPin(pin, {199, 100}, {-1000, -1000});
    const QRect smallest = pin->geometry();
    const QImage uncovered = copiedPin(pin);
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    draw(toolSpec(Tool::Mosaic), smallest.topLeft(), smallest.bottomRight() + QPoint(5, 5));
    QTest::keyClick(m_view, Qt::Key_Escape);
    QCOMPARE(pin->geometry(), smallest);
    const QImage covered = copiedPin(pin);
    QCOMPARE(changedPixels(uncovered, covered).size(), covered.width() * covered.height());
}

// 按住 Shift 拖动边或角时，宽和高可以分开改变。
void CaptureTest::pinCanBeStretched()
{
    const QRect original(300, 200, 200, 100);
    PinnedImage *pin = pinSelection(gradientFrame(), original);
    const QImage image = copiedPin(pin);
    dragPin(pin, {199, 50}, {100, 40}, Qt::ShiftModifier);
    QCOMPARE(pin->geometry(), QRect(300, 200, 300, 100));
    dragPin(pin, {1, 1}, {-20, -60}, Qt::ShiftModifier);
    QCOMPARE(pin->geometry(), QRect(280, 140, 320, 160));
    // 复制的图片和看到的形状一样。宽和高放大的倍数相同，所以还是原来的像素。
    const QImage stretched = copiedPin(pin);
    QCOMPARE(stretched.size(), QSize(400, 200));
    dragPin(pin, {160, 159}, {0, -80}, Qt::ShiftModifier);
    QCOMPARE(pin->geometry(), QRect(280, 140, 320, 80));
    const QImage flat = copiedPin(pin);
    QCOMPARE(flat.size(), QSize(640, 160));
    QCOMPARE(flat.devicePixelRatio(), kScale);
    QCOMPARE(flat.dotsPerMeterX(), image.dotsPerMeterX());
    QCOMPARE(flat.colorSpace(), image.colorSpace());

    // 不按 Shift 时保持现在的长宽比。
    dragPin(pin, {319, 79}, {-160, -40});
    QCOMPARE(pin->geometry(), QRect(280, 140, 160, 40));
    QCOMPARE(copiedPin(pin), flat);
    // 拖动途中松开 Shift，从按下时的形状按比例变化。
    const QPoint corner = pin->mapToGlobal(QPoint(159, 39));
    const auto moveTo = [&](const QPoint &offset, Qt::KeyboardModifiers modifiers) {
        QTest::mouseEvent(QTest::MouseMove, pin, Qt::LeftButton, modifiers, pin->mapFromGlobal(corner + offset));
    };
    QTest::mousePress(pin, Qt::LeftButton, Qt::ShiftModifier, {159, 39});
    moveTo({10, 60}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), QSize(170, 100));
    moveTo({160, 0}, {});
    QCOMPARE(pin->size(), QSize(320, 80));
    QTest::mouseRelease(pin, Qt::LeftButton, {}, pin->mapFromGlobal(corner + QPoint(160, 0)));
    QCOMPARE(copiedPin(pin), flat);

    // 拉回原来的形状，像素也和原来一样。
    dragPin(pin, {319, 79}, {-120, 20}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), original.size());
    QCOMPARE(difference(copiedPin(pin), image), "");
    // 和按比例缩放时一样，不会小到找不到。
    dragPin(pin, {199, 50}, {-1000, 0}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), QSize(24, 100));
    dragPin(pin, {12, 99}, {0, 100000}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), QSize(24, 8192));
}

// 翻转、旋转和改变大小时，标注跟着图片变，之后仍然可以选中、移动和删除。
void CaptureTest::pinAnnotationsFollowTransforms()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    const QPoint from(200, 200);
    const QPoint to(420, 260);
    // 一定在标注上、又不在手柄上的一点：图形的边缘，线条的中点，第一个字，序号的正中。
    const bool ellipse = spec.tool == Tool::Ellipse || (spec.tool == Tool::Spotlight && variant == 1);
    const QPoint onItem = ellipse   ? QPoint(232, 251)
        : isShape(spec.tool)        ? QPoint(250, 200)
        : spec.tool == Tool::Text   ? QPoint(216, 216)
        : spec.tool == Tool::Number ? to
                                    : (from + to) / 2;
    PinnedImage *pin = pinSelection(spec.tool == Tool::Mosaic ? gradientFrame() : plainFrame());
    QImage blank = copiedPin(pin);
    annotatePin(pin);
    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    draw(spec, from, to);
    clickButton(toolbar(), "完成标注");

    // 每一步之后，标注上的那一点换算到贴图里的新位置。
    QPointF point = onItem - kSelection.topLeft();
    const auto check = [&](const QImage &expected, bool roughly = false) {
        const auto same = roughly ? looksAlike : [](const QImage &a, const QImage &b) { return looksSame(a, b); };
        QVERIFY(same(copiedPin(pin), expected));
        const QSize shownSize = pin->size() * kScale;
        QVERIFY(looksAlike(shownPin(pin), expected.scaled(shownSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
        const QPoint place = pin->geometry().topLeft() + point.toPoint();
        annotatePin(pin);
        // 再按一次方向相反的拖动，标注回到原处。
        for (const QPoint &offset : {QPoint(30, 10), QPoint(-30, -10)}) {
            const QPoint start = offset.x() > 0 ? place : place + QPoint(30, 10);
            const QImage before = copiedPin(pin);
            hover(m_view, m_view->mapFromGlobal(start));
            QCOMPARE(m_view->cursor().shape(), Qt::SizeAllCursor);
            drag(m_view, m_view->mapFromGlobal(start), m_view->mapFromGlobal(start + offset));
            QVERIFY(copiedPin(pin) != before);
        }
        clickButton(toolbar(), "完成标注");
        QVERIFY(same(copiedPin(pin), expected));
    };
    QImage image = copiedPin(pin);
    choosePinMenu(pin, "水平翻转");
    image = image.flipped(Qt::Horizontal);
    point.setX(pin->width() - point.x());
    check(image);
    choosePinMenu(pin, "向右旋转 90°");
    image = image.transformed(QTransform().rotate(90));
    point = QPointF(pin->width() - point.y(), point.x());
    check(image);
    choosePinMenu(pin, "垂直翻转");
    image = image.flipped(Qt::Vertical);
    point.setY(pin->height() - point.y());
    check(image);
    // 放大到 1.2 倍，图片的像素不变。
    QCOMPARE(pin->size(), QSize(300, 500));
    dragPin(pin, {299, 499}, {60, 100});
    QCOMPARE(pin->size(), QSize(360, 600));
    point *= 1.2;
    // 改变过大小的文字，可能整体偏一个像素。
    const bool isText = spec.tool == Tool::Text;
    check(image, isText);
    // 压扁一半，复制的图片也跟着变。拉回来以后和原来一样。
    dragPin(pin, {180, 599}, {0, -300}, Qt::ShiftModifier);
    point.ry() /= 2;
    check(image.scaled(720, 600, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), true);
    dragPin(pin, {180, 299}, {0, 300}, Qt::ShiftModifier);
    point.ry() *= 2;
    check(image, isText);

    // 删掉以后只剩原来的图片。
    const QRect place = pin->geometry();
    annotatePin(pin);
    clickView(place.topLeft() + point.toPoint());
    QTest::keyClick(m_view, Qt::Key_Backspace);
    QTest::keyClick(m_view, Qt::Key_Escape);
    blank = blank.flipped(Qt::Horizontal).transformed(QTransform().rotate(90)).flipped(Qt::Vertical);
    QCOMPARE(difference(copiedPin(pin), blank), "");
}

// 涂抹的马赛克跟着图片变，不会露出遮住的内容，也不会换颜色。
void CaptureTest::brushedMosaicFollowsTransforms()
{
    PinnedImage *pin = pinSelection(gradientFrame());
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons().last()->click();
    draw(toolSpec(Tool::Mosaic), {200, 200}, {420, 260});
    clickButton(toolbar(), "完成标注");
    const QImage image = copiedPin(pin);
    choosePinMenu(pin, "向左旋转 90°");
    choosePinMenu(pin, "向左旋转 90°");
    const QImage turned = copiedPin(pin);
    // 只有笔迹的边缘差一个像素。
    QVERIFY(changedPixels(turned, image.transformed(QTransform().rotate(180))).size() < 2000);
}

// 贴图转过、翻转过以后，仍然可以在原处改文字。
void CaptureTest::turnedTextCanBeEdited()
{
    PinnedImage *pin = pinSelection(plainFrame());
    annotatePin(pin);
    clickAndType({200, 200}, "甲乙丙丁");
    const QRect box = onScreen(textEditor()).translated(-kSelection.topLeft());
    clickButton(toolbar(), "完成标注");
    const QImage before = copiedPin(pin);
    choosePinMenu(pin, "向右旋转 90°");
    choosePinMenu(pin, "水平翻转");

    // 输入框正好盖住转过以后的文字。
    const QRect turned(box.y(), box.x(), box.height(), box.width());
    const QPoint origin = pin->geometry().topLeft();
    annotatePin(pin);
    const QPoint start = origin + turned.topLeft();
    const QPoint middle(start.x() + turned.width() / 2, start.y());
    clickView(middle + QPoint(0, 10));
    clickView(middle + QPoint(0, 10));
    QVERIFY(textEditor());
    QCOMPARE(onScreen(textEditor()), turned.translated(origin));
    // 文字从上往下排，点最上面，光标到开头。
    QTest::mouseClick(textEditor()->viewport(), Qt::LeftButton, {}, {turned.width() / 2, 1});
    QCOMPARE(textEditor()->textCursor().position(), 0);
    const QRectF top = QGuiApplication::inputMethod()->cursorRectangle();
    QVERIFY(top.width() > top.height());
    QTest::mouseClick(textEditor()->viewport(), Qt::LeftButton, {}, {turned.width() / 2, turned.height() - 1});
    QCOMPARE(textEditor()->textCursor().position(), 4);
    // 输入法选字的窗口跟着光标走。
    QVERIFY(QGuiApplication::inputMethod()->cursorRectangle().top() > top.top() + 40);

    // 光标和选中的范围画在文字上。
    const auto painted = [&] { return textEditor()->grab().toImage(); };
    const QImage atEnd = painted();
    QInputMethodEvent composing("戊己", {{QInputMethodEvent::Cursor, 1, 1, {}}});
    QApplication::sendEvent(QApplication::focusWidget(), &composing);
    QVERIFY(painted() != atEnd);
    typeText("");
    QTest::keyClick(textEditor(), Qt::Key_Home);
    const QImage atStart = painted();
    QVERIFY(atStart != atEnd);
    QTest::keySequence(textEditor(), QKeySequence::SelectAll);
    QVERIFY(changedPixels(atStart, painted()).size() > atStart.width() * atStart.height() / 3);
    // 换成同样的字，结果和直接翻转一样。
    typeText("甲乙丙丁");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    clickButton(toolbar(), "完成标注");
    QVERIFY(looksSame(copiedPin(pin), before.transformed(QTransform().rotate(90)).flipped(Qt::Horizontal)));
}

// 标注时只多了工具栏，图片和工具栏以外的地方仍然可以操作下面的程序。
void CaptureTest::pinLeavesDesktopUsableWhileAnnotating()
{
    PinnedImage *pin = pinSelection(gradientFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    const auto covers = [&](const QPoint &pos) { return pin->mask().contains(pin->mapFromGlobal(pos)); };
    QVERIFY(covers({301, 201}));
    QVERIFY(covers(onScreen(toolbar()).center()));
    QVERIFY(covers(onScreen(propertyBar()).center()));
    for (const QPoint &outside :
         {QPoint(290, 250), QPoint(510, 250), QPoint(400, 190), onScreen(toolbar()).topLeft() - QPoint(0, 3)})
        QVERIFY(!covers(outside));
    // 指针移到外面时，由下面的程序决定样子。
    hover(pin, pin->mapFromGlobal(QPoint(400, 250)));
    const QCursor drawing = pin->cursor();
    cursorRefreshes = 0;
    hover(pin, pin->mapFromGlobal(onScreen(toolbar()).topLeft() - QPoint(0, 3)));
    QCOMPARE(pin->cursor(), drawing);
    QCOMPARE(cursorRefreshes, 0);

    // 下方放不下时，工具栏放到上方。
    PinnedImage *low = pinSelection(plainFrame(), QRect(300, 400, 200, 100));
    dragPin(low, {100, 50}, {0, low->screen()->availableGeometry().bottom() - 510});
    const QRect place = low->geometry();
    annotatePin(low);
    QVERIFY(onScreen(toolbar()).bottom() < place.top());
    // 图片大半在屏幕外时，工具栏仍然完整地留在屏幕里。
    QTest::keyClick(low, Qt::Key_Escape);
    dragPin(low, {100, 50}, {-450, 0});
    annotatePin(low);
    QVERIFY(low->screen()->geometry().contains(onScreen(toolbar())));
}

// 没有选工具时，标注途中也能移动、缩放、翻转贴图，工具栏跟着它。
void CaptureTest::pinCanBeAdjustedWhileAnnotating()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), {320, 220}, {360, 240});
    const QImage drawn = copiedPin(pin);
    // 滚轮调的是工具的粗细，和截图时一样，不改变不透明度。
    const auto wheel = [&] {
        const QPointF pos = pin->mapFromGlobal(QPointF(400, 250));
        QWheelEvent event(pos, pin->mapToGlobal(pos), {}, {0, -QWheelEvent::DefaultDeltasPerStep}, Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(pin, &event);
    };
    variantButtons()[kOutlined]->click();
    wheel();
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 3);
    variantButtons()[kFilled]->click();
    closeTool();
    const QRect bar = onScreen(toolbar());
    const auto dragOnScreen = [&](const QPoint &from, const QPoint &offset) {
        dragPin(pin, pin->mapFromGlobal(from), offset);
    };
    dragOnScreen({450, 250}, {-60, -40});
    QCOMPARE(onScreen(toolbar()), bar.translated(-60, -40));
    QCOMPARE(copiedPin(pin), drawn);
    // 右下角现在是 (440, 260)。
    hover(pin, pin->mapFromGlobal(QPoint(438, 258)));
    QCOMPARE(pin->cursor().shape(), Qt::SizeFDiagCursor);
    dragOnScreen({438, 258}, {200, 100});
    QCOMPARE(onScreen(toolbar()), bar.translated(140, 60));
    QVERIFY(looksSame(copiedPin(pin), drawn));
    // 没有选工具时滚轮也不改变不透明度，双击也不会关掉画了一半的贴图。
    wheel();
    QCOMPARE(pin->windowOpacity(), 1.0);
    doubleClick(pin, pin->mapFromGlobal(QPoint(600, 300)));
    QVERIFY(pin->isVisible());
    choosePinMenu(pin, "水平翻转");
    QVERIFY(toolbar()->isVisible());
    QVERIFY(looksSame(copiedPin(pin), drawn.flipped(Qt::Horizontal)));
    // 标注现在在 (560..., 200...)，放大了一倍，点它的中间可以选中。
    clickView({580, 220});
    QTest::keyClick(pin, Qt::Key_Backspace);
    QTest::keyClick(pin, Qt::Key_Escape);
    QCOMPARE(pin->geometry(), QRect(240, 160, 400, 200));
    QImage blank = drawn;
    blank.fill(Qt::white);
    QCOMPARE(difference(copiedPin(pin), blank), "");

    // 正在输入文字时旋转，输入框跟着文字转，还可以接着输入。
    annotatePin(pin);
    clickAndType({260, 180}, "文");
    const QRect before = onScreen(textEditor()).translated(-240, -160);
    choosePinMenu(pin, "向右旋转 90°");
    QVERIFY(textEditor());
    const QRect turned(200 - before.y() - before.height(), before.x(), before.height(), before.width());
    QCOMPARE(onScreen(textEditor()), turned.translated(340, 60));
    QCOMPARE(pin->mask().contains(textEditor()->geometry()), true);
    pin->activateWindow();
    typeText("字");
    QCOMPARE(textEditor()->toPlainText(), "文字");
}

// 标注超出图片时，露在外面的手柄仍然能拖动。
void CaptureTest::handlesOutsidePinStayReachable()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    openShape(Tool::Rectangle, kOutlined);
    draw(toolSpec(Tool::Rectangle), {320, 220}, {560, 180});
    const auto covers = [&](const QPoint &pos) { return pin->mask().contains(pin->mapFromGlobal(pos)); };
    QVERIFY(covers({560, 180}));
    // 角的外侧用来旋转。
    QVERIFY(covers({568, 172}));
    QVERIFY(!covers({530, 195}));
    hover(pin, pin->mapFromGlobal(QPoint(560, 180)));
    QCOMPARE(pin->cursor().shape(), Qt::SizeBDiagCursor);
    drag(pin, pin->mapFromGlobal(QPoint(560, 180)), pin->mapFromGlobal(QPoint(480, 280)));
    // 拖回来以后，外面不再占用。
    QVERIFY(!covers({560, 180}));
}

// 屏幕上有几行文字，lines 是每行的位置和内容，单位是逻辑像素。和真实的界面一样用系统字体。
platform::ScreenFrame textFrame(const QList<std::pair<QPoint, QString>> &lines, int pixelSize = 14)
{
    platform::ScreenFrame frame = plainFrame();
    QPainter painter(&frame.image);
    QFont font(kInterfaceFont);
    font.setPixelSize(pixelSize);
    painter.setFont(font);
    for (const auto &[pos, text] : lines)
        painter.drawText(pos, text);
    return frame;
}

// textFrame() 里从 pos 开始写的文字，prefix 后面的 text 在屏幕上的范围。
QRect textArea(const QPoint &pos, const QString &prefix, const QString &text)
{
    QFont font(kInterfaceFont);
    font.setPixelSize(14);
    const QFontMetrics metrics(font);
    const int left = metrics.horizontalAdvance(prefix);
    return metrics.tightBoundingRect(text).translated(pos + QPoint(left, 0));
}

// 以 center 为正中，在 image 上画一个内容是 text 的二维码，返回它的范围，单位是图片的像素。
QRect drawQr(QImage *image, const QPoint &center, const QString &text,
             ZXing::CharacterSet encoding = ZXing::CharacterSet::UTF8)
{
    const ZXing::BitMatrix code =
        ZXing::QRCode::Writer().setMargin(0).setEncoding(encoding).encode(text.toStdWString(), 0, 0);
    // 边长接近 120 像素，每一格至少 2 像素。
    const int cell = std::max(2, 120 / code.width());
    const int side = code.width() * cell;
    const QRect area(center - QPoint(side / 2, side / 2), QSize(side, side));
    image->setDevicePixelRatio(1);
    QPainter painter(image);
    painter.fillRect(area.adjusted(-4 * cell, -4 * cell, 4 * cell, 4 * cell), Qt::white);
    for (int y = 0; y < code.height(); ++y) {
        for (int x = 0; x < code.width(); ++x) {
            if (code.get(x, y))
                painter.fillRect(QRect(area.topLeft() + QPoint(x, y) * cell, QSize(cell, cell)), Qt::black);
        }
    }
    return area;
}

// 屏幕上的 area 在导出的图片里的内容。
QImage partOf(const QImage &image, const QRect &area)
{
    return image.copy(QRect((area.topLeft() - kSelection.topLeft()) * kScale, area.size() * kScale));
}

// 图片里的文字全部被蓝色的噪点色块盖住，除了空白的地方看不到别的。
bool isCovered(const QImage &image)
{
    int covered = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.blue() - color.red() >= 80)
                ++covered;
            else if (color != Qt::white)
                return false;
        }
    }
    return covered > 0;
}

void CaptureTest::startSmartMosaic()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QVERIFY(button && button->isVisible() && button->isEnabled());
    QTest::mouseClick(button, Qt::LeftButton);
    // 识别完之前不能再点。
    QVERIFY(!button->isEnabled());
}

void CaptureTest::runSmartMosaic()
{
    startSmartMosaic();
    QTRY_VERIFY_WITH_TIMEOUT(propertyBar()->findChild<QToolButton *>("smartMosaic")->isEnabled(), 20000);
}

QString CaptureTest::smartMosaicStatus() const
{
    const auto *label = propertyBar()->findChild<QLabel *>("smartMosaicStatus");
    if (!label->isVisible())
        return {};
    const bool complete = label->width() >= label->sizeHint().width()
        && propertyBar()->rect().contains(QRect(label->mapTo(propertyBar(), QPoint()), label->size()))
        && m_view->rect().contains(propertyBar()->geometry());
    return complete ? label->text() : "显示不全：" + label->text();
}

// 屏幕上的一行文字，只有 secret 是隐私信息。
struct SecretLine {
    QString before;
    QString secret;
    QString after;
};

QPoint secretLinePos(qsizetype line)
{
    return {120, 110 + int(line) * 22};
}

platform::ScreenFrame secretFrame(const QList<SecretLine> &lines)
{
    QList<std::pair<QPoint, QString>> texts;
    for (const auto &[before, secret, after] : lines)
        texts.append({secretLinePos(texts.size()), before + secret + after});
    return textFrame(texts);
}

// covered 里只盖住了隐私信息，同一行里的其他文字和 blank 一样看得见。
void verifyOnlySecretsCovered(const QList<SecretLine> &lines, const QImage &blank, const QImage &covered)
{
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const auto &[before, secret, after] = lines[i];
        const QPoint pos = secretLinePos(i);
        QVERIFY2(isCovered(partOf(covered, textArea(pos, before, secret))), qPrintable(secret));
        // 紧挨着的一两个字可能盖住一点。
        const QRect start = textArea(pos, {}, before.chopped(2));
        const QRect end = textArea(pos, before + secret + after.first(3), after.sliced(3));
        QVERIFY2(partOf(covered, start) == partOf(blank, start), qPrintable(before + secret));
        QVERIFY2(partOf(covered, end) == partOf(blank, end), qPrintable(secret + after));
    }
}

void CaptureTest::smartMosaicCoversPrivateContent()
{
    const QList<SecretLine> lines{
        {"邮箱 ", "zhang.wei@example.com", " 用于接收各种通知"},
        {"手机号码：", "13812345678", "（已经验证过了）"},
        {"备用号码 ", "+86 139 1234 5678", " 只在上班时间接听"},
        {"身份证号 ", "11010519491231002X", " 有效期至 2036.05.01"},
        {"银行卡 ", "6222 0212 3456 7894", " 储蓄卡，尾号不变"},
        {"车牌号 ", "沪A·12345", " 停在地下二层"},
        {"服务器 ", "192.168.31.25", " 端口 2222，已经启动"},
        {"访问密钥 ", "sk-proj-Ab3dEfGh1JkLmN0pQrStUvWx", " 每月更换"},
        {"DB_PASSWORD=", "hunter2Secret!", " DB_PORT=5432"},
        {"密码：", "correct-horse", " 请不要告诉别人"},
        {"password: ", "Tq9(x7Lm2", " 每月更换一次"},
        {"客服座机 ", "021-61234567", " 工作日有人接听"},
        {"收货地址：", "上海市浦东新区世纪大道100号", " 放在门口就行"},
    };
    platform::ScreenFrame frame = secretFrame(lines);
    const QRect code = drawQr(&frame.image, {1060, 260}, "https://example.com");
    frame.image.setDevicePixelRatio(kScale);
    openWithSelection(frame);
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 识别出来的要能选中和调整，所以换成矩形。
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    startSmartMosaic();
    QVERIFY(propertyBar()->findChild<QToolButton *>("rectangle")->isChecked());
    QCOMPARE(smartMosaicStatus(), "正在识别…");
    QVERIFY(repaintsEverythingChangedBy(
        [&] { QTRY_VERIFY_WITH_TIMEOUT(propertyBar()->findChild<QToolButton *>("smartMosaic")->isEnabled(), 20000); }));
    QCOMPARE(smartMosaicStatus(), "盖住了 14 处，漏掉的点一下补上");

    const QImage covered = exported();
    QVERIFY(isCovered(covered.copy(code.translated(-kSelection.topLeft() * kScale))));
    verifyOnlySecretsCovered(lines, blank, covered);
    if (QTest::currentTestFailed())
        return;

    // 算一步，一次撤销全部去掉。
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), covered), "");
}

void CaptureTest::smartMosaicLeavesOtherTextAlone()
{
    openWithSelection(textFrame({
        {{120, 110}, "订单号 202612231234567890 一共 128 件，金额 ¥1,288.00"},
        {{120, 140}, "版本 26.4.1 (20E246) 构建于 2026-12-23 16:22:08"},
        {{120, 170}, "commit 6f41cde8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d5"},
        // 末位校验不对，不是银行卡号。
        {{120, 200}, "流水号 6222021234567890 已经入账"},
        {{120, 230}, "本机地址 127.0.0.1:8080，尺寸 1920 x 1080"},
        {{120, 260}, "const token = readToken2(input); 忘记密码？"},
        {{120, 290}, "password: string; 新iPhone 的 risk-assessment-framework-v2"},
    }));
    const QImage blank = exported();
    runSmartMosaic();
    QCOMPARE(difference(exported(), blank), "");
    QCOMPARE(smartMosaicStatus(), "没有找到隐私信息，点文字盖住整行");
    QVERIFY(!canUndo());
}

// 盖住的地方和自己画的矩形一样，可以选中、调整和删除。
#ifdef Q_OS_WIN
// 系统没有识别电话和地址的接口，规则是自己写的。
void CaptureTest::smartMosaicCoversContacts_data()
{
    QTest::addColumn<QList<SecretLine>>("lines");
    QTest::newRow("电话") << QList<SecretLine>{
        {"公司总机 ", "010-12345678转8001", " 周一到周五"}, {"西湖分店 ", "(0571) 8888 8888", " 全年都有人接听"},
        {"传真号：", "02161234567", "，发送之前先联系"},    {"客服 ", "400-820-8820", " 不收长途费用"},
        {"台北店 ", "02-2345-6789", " 需要提前预约"},       {"美国分部 ", "+1 (415) 555-2671", " 时差十六小时"},
        {"纽约 ", "212-555-0187", " 接听的人只说英文"},     {"联系电话：", "61234567", " 没有写明区号"},
    };
    QTest::newRow("地址") << QList<SecretLine>{
        {"我们公司在", "杭州市西湖区文三路478号华星时代广场A座1203", "，欢迎来参观"},
        {"现在我住", "幸福小区3号楼2单元401", "，来之前先联系"},
        {"寄到 ", "北京市海淀区中关村大街27号院3号楼", " 前台会代收"},
        {"老家在", "湖南省长沙县星沙街道开元东路", "，好多年没回去"},
        {"分店开在", "台北市信义区信义路五段7号", "，附近有一家书店"},
        {"办公室 ", "350 Fifth Avenue, New York, NY 10118", " 进门要先登记"},
    };
}

void CaptureTest::smartMosaicCoversContacts()
{
    QFETCH(const QList<SecretLine>, lines);
    openWithSelection(secretFrame(lines));
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    runSmartMosaic();
    verifyOnlySecretsCovered(lines, blank, exported());
}

void CaptureTest::smartMosaicLeavesTextLikeContactsAlone()
{
    openWithSelection(textFrame({
        {{120, 110}, "上海市今天天气很好，全省各市县的道路畅通"},
        {{120, 140}, "地铁10号线国贸站，从安全通道3号门出去"},
        {{120, 170}, "按照市政府100号文件办理，请到3号窗口"},
        {{120, 200}, "端口 8080-9090，价格 3000-4000 元"},
        {{120, 230}, "流水号 6222 0212 3456 7890 已经入账"},
        {{120, 260}, "型号 0001-23456789，会议号 412 345 678"},
        {{120, 290}, "10 Best Way to learn C++, 3 Google Drive files"},
    }));
    const QImage blank = exported();
    runSmartMosaic();
    QCOMPARE(difference(exported(), blank), "");
}
#endif

void CaptureTest::smartMosaicCanBeCorrected()
{
    const QString phone = "13812345678";
    const QString email = "zhang.wei@example.com";
    openWithSelection(textFrame({{{150, 150}, phone}, {{150, 250}, email}}));
    const QRect phoneArea = textArea({150, 150}, {}, phone);
    const QRect emailArea = textArea({150, 250}, {}, email);
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 指着手机号的箭头不算打过码。
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {300, 200}, phoneArea.center());
    runSmartMosaic();
    QVERIFY(isCovered(partOf(exported(), phoneArea)));
    QVERIFY(isCovered(partOf(exported(), emailArea)));

    // 再点一次不会叠上第二层，删掉以后就露出来。
    const QImage covered = exported();
    runSmartMosaic();
    QCOMPARE(difference(exported(), covered), "");
    clickView(emailArea.center());
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(partOf(exported(), emailArea), partOf(blank, emailArea));
    QVERIFY(isCovered(partOf(exported(), phoneArea)));
    // 删掉的再点一次会重新盖上。
    runSmartMosaic();
    QCOMPARE(difference(exported(), covered), "");
}

// 漏掉的文字点一下就盖住整行，再拖两头调整长度。
void CaptureTest::clickingTextCoversItsLine()
{
    const QString text = "手机号 1234567 没有被识别到";
    openWithSelection(textFrame({{{150, 150}, text}, {{150, 250}, "第二行也要盖住"}}));
    const QRect first = textArea({150, 150}, {}, text);
    const QRect second = textArea({150, 250}, {}, "第二行也要盖住");
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 还没有识别过，点了没有反应。
    clickView(first.center());
    QCOMPARE(difference(exported(), blank), "");

    runSmartMosaic();
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(repaintsEverythingChangedBy([&] { clickView(first.center()); }));
    QVERIFY(isCovered(partOf(exported(), first)));
    QCOMPARE(partOf(exported(), second), partOf(blank, second));
    // 刚盖住的是选中的，拖右边的手柄缩短。
    const QRect changed = [&] {
        const QList<QPoint> pixels = changedPixels(blank, exported());
        const auto [left, right] = std::ranges::minmax_element(pixels, {}, &QPoint::x);
        return QRect(QPoint(left->x(), 0) / kScale, QPoint(right->x(), 0) / kScale).translated(kSelection.topLeft());
    }();
    const QRect number = textArea({150, 150}, "手机号 ", "1234567");
    const QRect rest = textArea({150, 150}, "手机号 1234567 没", "有被识别到");
    drag(m_overlay, {changed.right() + 1, first.center().y()}, {number.right() + 6, first.center().y()});
    QVERIFY(isCovered(partOf(exported(), number)));
    QCOMPARE(partOf(exported(), rest), partOf(blank, rest));

    // 接着点另一行，不用先取消选中。
    clickView(second.center());
    QVERIFY(isCovered(partOf(exported(), second)));
    // 点空白的地方只取消选中，拖动仍然是画矩形。
    const QImage covered = exported();
    clickView({450, 330});
    QCOMPARE(difference(exported(), covered), "");
    QVERIFY(drawnOnce({450, 300, 60, 40}) != covered);
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(partOf(exported(), second), partOf(blank, second));
    QVERIFY(isCovered(partOf(exported(), number)));

    // 用其他工具点文字，不会打码。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    const QImage before = exported();
    clickView(second.center());
    QCOMPARE(difference(exported(), before), "");
    // 用画笔时点一下是补一个圆点，不显示点文字的提示。
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(!smartMosaicStatus().isEmpty());
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    QCOMPARE(smartMosaicStatus(), "");
    clickView(second.center());
    QVERIFY(!isCovered(partOf(exported(), second)));
}

void CaptureTest::smartMosaicReportsNothingFound_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("status");
    QTest::newRow("没有文字") << "" << "没有识别到文字，请手动打码";
    QTest::newRow("没有隐私信息") << "今天天气不错" << "没有找到隐私信息，点文字盖住整行";
}

void CaptureTest::smartMosaicReportsNothingFound()
{
    QFETCH(QString, text);
    QFETCH(QString, status);
    openWithSelection(textFrame({{{150, 150}, text}}));
    const QImage blank = exported();
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), status);
    QCOMPARE(difference(exported(), blank), "");
}

// 识别时可以接着画，画到一半识别完了也不会打断。
void CaptureTest::smartMosaicWaitsForDrawing()
{
    const QString phone = "13812345678";
    openWithSelection(textFrame({{{150, 150}, phone}}));
    const QRect area = textArea({150, 150}, {}, phone);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    startSmartMosaic();
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    variantButtons()[kFilled]->click();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 250});
    QTest::mouseMove(m_overlay, {350, 280});
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QVERIFY(isCovered(partOf(exported(), area)));
    QTest::mouseMove(m_overlay, {400, 300});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(openedTool(), "矩形");
    // 正在画的是选中的，删掉它以后打的码还在。
    const QImage drawn = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QVERIFY(exported() != drawn);
    QVERIFY(isCovered(partOf(exported(), area)));
}

// 识别时换了选区，之前的结果不能画到新的选区里。
void CaptureTest::reselectingDiscardsSmartMosaic()
{
    openWithSelection(textFrame({{{150, 150}, "13812345678"}}));
    const QImage blank = exported();
    startSmartMosaic();
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 300});
    QVERIFY(!m_overlay->hasSelection());
    closeTool();
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(smartMosaicStatus(), "");
    // 上一个选区里识别出的文字也不再有反应。
    runSmartMosaic();
    QVERIFY(exported() != blank);
    QTest::keyClick(m_overlay, Qt::Key_Z, Qt::ControlModifier);
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 300});
    closeTool();
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(smartMosaicStatus(), "");
    clickView({180, 146});
    QCOMPARE(difference(exported(), blank), "");
}

// 长图里翻到别处才看得见的内容也一起处理。
void CaptureTest::smartMosaicCoversWholeLongCapture()
{
    ScrollingPage page({1360, 6000});
    page.page.fill(Qt::white);
    QPainter painter(&page.page);
    QFont font(kInterfaceFont);
    font.setPixelSize(28);
    painter.setFont(font);
    // 滚动时靠这些文字对上相邻的两帧。
    for (int y = 140; y < 5800; y += 44)
        painter.drawText(900, y, QString("第 %1 行").arg(y));
    painter.drawText(120, 300, "13812345678");
    painter.drawText(120, 4000, "13987654321");
    painter.end();
    const QRect code = drawQr(&page.page, {180, 4460}, "https://example.com");
    startLongCapture(page);
    page.scrollTo({0, 4300});
    const QImage blank = stoppedLongCapture();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "盖住了 3 处，漏掉的点一下补上");
    const QImage covered = exported();
    const QPoint start = page.visible(kSelection, {}).topLeft();
    for (const QRect &area : {QRect(110, 270, 240, 40), QRect(110, 3970, 240, 40), code}) {
        const QRect place = area.translated(-start);
        QVERIFY(blank.rect().contains(place));
        QVERIFY(isCovered(covered.copy(place)));
    }
}

// 贴图也能用。移动、翻转或改变大小以后，点文字补上的位置仍然是对的。
void CaptureTest::smartMosaicFollowsPin()
{
    const QString phone = "13812345678";
    const QString missed = "第二行也要盖住";
    PinnedImage *pin = pinSelection(textFrame({{{150, 150}, phone}, {{150, 250}, missed}}));
    const QRect phoneArea = textArea({150, 150}, {}, phone);
    const QRect missedArea = textArea({150, 250}, {}, missed);
    const QPoint missedCenter = missedArea.center() - kSelection.topLeft();
    annotatePin(pin);
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    // 识别时移动贴图没有影响。
    startSmartMosaic();
    closeTool();
    dragPin(pin, pin->mapFromGlobal(QPoint(400, 300)), {20, 10});
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QVERIFY(isCovered(partOf(copiedPin(pin), phoneArea)));

    // 水平翻转，再从右下角缩小到一半，然后点第二行。
    choosePinMenu(pin, "水平翻转");
    const QPoint corner = kSelection.topLeft() + QPoint(20, 10);
    dragPin(pin, pin->mapFromGlobal(corner + QPoint(kSelection.width() - 1, kSelection.height() - 1)), {-250, -150});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    clickView(corner + QPoint(kSelection.width() - missedCenter.x(), missedCenter.y()) / 2);
    const QImage image = copiedPin(pin).flipped(Qt::Horizontal);
    QVERIFY(isCovered(partOf(image, missedArea)));
    QVERIFY(isCovered(partOf(image, phoneArea)));

    // 识别到一半翻转了贴图，结果对不上了，不画上去。
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    const QImage blank = copiedPin(pin);
    startSmartMosaic();
    choosePinMenu(pin, "水平翻转");
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QCOMPARE(smartMosaicStatus(), "");
    QCOMPARE(difference(copiedPin(pin), blank.flipped(Qt::Horizontal)), "");
}

// 占住后台线程，销毁或 release() 之前二维码一直识别不完。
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

// 白色的屏幕上有几个二维码，第一项是二维码正中在屏幕上的位置。
platform::ScreenFrame qrFrame(const QList<std::pair<QPoint, QString>> &codes)
{
    platform::ScreenFrame frame = plainFrame();
    for (const auto &[center, text] : codes)
        drawQr(&frame.image, center * kScale, text);
    frame.image.setDevicePixelRatio(kScale);
    return frame;
}

QList<QPoint> CaptureTest::qrMarkers() const
{
    QList<QPoint> markers;
    for (const QWidget *marker : m_overlay->findChildren<QWidget *>("qrMarker")) {
        if (marker->isVisible())
            markers.append(marker->geometry().center() + QPoint(1, 1));
    }
    std::ranges::sort(markers, {}, &QPoint::y);
    return markers;
}

QWidget *CaptureTest::qrCard() const
{
    auto *card = m_overlay->findChild<QWidget *>("qrCard");
    return card && card->isVisible() ? card : nullptr;
}

bool CaptureTest::openQrCard(const QPoint &code)
{
    if (!QTest::qWaitFor([&] { return qrMarkers().contains(code); }))
        return false;
    hover(m_overlay, code);
    return qrCard();
}

QStringList CaptureTest::qrButtons() const
{
    QList<QToolButton *> buttons = qrCard()->findChildren<QToolButton *>();
    std::ranges::sort(buttons, {}, &QWidget::x);
    QStringList names;
    for (const QToolButton *button : buttons) {
        if (button->isVisible())
            names.append(button->text());
    }
    return names;
}

void CaptureTest::qrCodeInSelectionIsMarked()
{
    const QPoint inside(300, 200);
    platform::ScreenFrame frame = qrFrame({
        {inside, "你好"},
        {{700, 200}, "在选区外面"},
        {{600, 330}, "只有一半在选区里"},
    });
    // 内容不是文字的没有圆点。
    drawQr(&frame.image, {960, 460}, QStringLiteral("\u0001\u0002\u0003\u0004\u0005\u0006"),
           ZXing::CharacterSet::BINARY);
    frame.image.setDevicePixelRatio(kScale);
    BusyThreads busy;
    openWithSelection(frame);
    const QImage before = shown();
    QVERIFY(repaintsEverythingChangedBy([&] {
        busy.release();
        QTRY_COMPARE(qrMarkers(), QList{inside});
    }));

    // 圆点画在正中，码的四周仍然看得见，也不会截进图片里。
    const QList<QPoint> changed = changedPixels(before, shown());
    const auto [top, bottom] = std::ranges::minmax_element(changed, {}, &QPoint::y);
    const auto [left, right] = std::ranges::minmax_element(changed, {}, &QPoint::x);
    const QRect dot(QPoint(left->x(), top->y()), QPoint(right->x(), bottom->y()));
    QVERIFY((dot.center() - inside * kScale).manhattanLength() <= 2);
    QVERIFY(dot.width() >= 30 && dot.width() <= 60);
    QCOMPARE(difference(exported(), frame.image.copy(QRect(kSelection.topLeft() * kScale, kSelection.size() * kScale))),
             "");
    // 鼠标移上去之前不显示内容。
    QVERIFY(!qrCard());
}

void CaptureTest::qrMarkersFollowSelection()
{
    const QPoint first(300, 200);
    const QPoint second(660, 200);
    open({qrFrame({{first, "一"}, {second, "二"}})});
    // 第一次还没有识别完就改了选区，结果不能用在新的选区里。
    BusyThreads busy;
    drag(m_overlay, {200, 100}, {400, 300});
    drag(m_overlay, {250, 150}, {610, 150});
    QCOMPARE(m_overlay->selection().topLeft(), QPoint(560, 100));
    busy.release();
    QCoreApplication::processEvents();
    QCOMPARE(qrMarkers(), QList{second});

    // 拖动选区时和工具栏一样收起来，松开后重新识别。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {560, 280});
    QTest::mouseMove(m_overlay, {400, 280});
    QTest::mouseMove(m_overlay, {240, 280});
    QCOMPARE(qrMarkers(), QList<QPoint>());
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {240, 280});
    QTRY_COMPARE(qrMarkers().size(), 2);

    // 识别完之前换过选区又换回来，不会叠上两层圆点。
    busy.occupy();
    for (const QPoint &pos : {QPoint(300, 280), QPoint(320, 280), QPoint(300, 280)}) {
        const QPoint edge(m_overlay->selection().x(), 280);
        drag(m_overlay, edge, pos);
    }
    busy.release();
    QCoreApplication::processEvents();
    QCOMPARE(qrMarkers(), QList{second});

    // 放弃选区以后没有圆点。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {500, 280});
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(qrMarkers(), QList<QPoint>());
}

void CaptureTest::qrContentStaysOnScreen_data()
{
    QTest::addColumn<QPoint>("code");
    QTest::newRow("中间") << QPoint(400, 300);
    QTest::newRow("左上角") << QPoint(31, 31);
    QTest::newRow("右下角") << QPoint(770, 570);
}

void CaptureTest::qrContentStaysOnScreen()
{
    QFETCH(QPoint, code);
    const QString text = "https://example.com/" + QString(200, 'a');
    open({qrFrame({{code, text}})});
    // 选区紧贴着二维码，面板显示在选区外面。
    drag(m_overlay, code - QPoint(30, 30), code + QPoint(30, 30));
    QVERIFY(openQrCard(code));
    QCOMPARE(qrText(), text);
    const QRect card = qrCard()->geometry();
    QVERIFY(m_overlay->rect().contains(card));
    QVERIFY(!card.contains(code));
    // 没有盖住别的控件底下。
    for (const QPoint &pos : {card.topLeft(), card.center(), card.bottomRight()})
        QVERIFY(qrCard() == m_overlay->childAt(pos) || qrCard()->isAncestorOf(m_overlay->childAt(pos)));
    // 没有空格的内容也会换行，全部看得见。
    const auto *shownText = qrCard()->findChild<QTextEdit *>();
    QVERIFY(shownText->document()->size().width() <= shownText->viewport()->width());
    QVERIFY(shownText->document()->size().height() <= shownText->viewport()->height());
    QVERIFY(qrCard()->rect().contains(shownText->geometry()));
}

void CaptureTest::qrContentShowsWhileHovered()
{
    const QPoint first(300, 160);
    const QPoint second(500, 160);
    openWithSelection(qrFrame({{first, "一"}, {second, "二"}}));
    QVERIFY(repaintsEverythingChangedBy([&] { QVERIFY(openQrCard(first)); }));
    QCOMPARE(qrText(), "一");
    // 从圆点移到面板上，经过中间的空隙时不会消失。
    const QRect card = qrCard()->geometry();
    for (int y = first.y(); y < card.y(); ++y) {
        hover(m_overlay, {first.x(), y});
        QVERIFY(qrCard());
    }
    for (QWidget *part : QList<QWidget *>{qrCard()} + qrCard()->findChildren<QWidget *>()) {
        if (part->isVisible())
            hover(part, part->rect().center());
        QVERIFY(qrCard());
    }
    // 移到别处就消失，移到另一个上显示它的内容。
    hover(m_overlay, {400, 330});
    QVERIFY(!qrCard());
    QVERIFY(openQrCard(first));
    hover(m_overlay, second);
    QCOMPARE(qrText(), "二");
    QVERIFY(qrCard()->geometry() != card);

    // 拖着标注经过圆点时不显示内容。
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {380, 300}, {420, 340});
    closeTool();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 320});
    QTest::mouseMove(m_overlay, first);
    QVERIFY(!qrCard());
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, first);
    QVERIFY(openQrCard(first));
    // 鼠标移到另一块屏幕上。
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(m_overlay, &leave);
    QVERIFY(!qrCard());
}

void CaptureTest::qrContentCanBeCopied_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("文字") << "桌号 12\n扫码点餐";
    QTest::newRow("网址后面还有别的") << "https://example.com 提取码 1234";
    QTest::newRow("其他程序的链接") << "weixin://dl/business/?t=abc";
    QTest::newRow("不完整的网址") << "https:example";
    QTest::newRow("没有写协议") << "example.com/a";
}

// 内容不是网址时只能复制。
void CaptureTest::qrContentCanBeCopied()
{
    QFETCH(QString, text);
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    QCOMPARE(qrText(), text);
    QCOMPARE(qrButtons(), QStringList{"复制"});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(qrCard(), "复制");
    QCOMPARE(QGuiApplication::clipboard()->text(), text);
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(previousAppRestored);
}

void CaptureTest::qrLinkCanBeOpened_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QUrl>("url");
    QTest::newRow("https") << "https://example.com/a?b=1&c=%E4%B8%AD#d"
                           << QUrl("https://example.com/a?b=1&c=%E4%B8%AD#d");
    QTest::newRow("http") << "http://example.com" << QUrl("http://example.com");
    QTest::newRow("大写") << "HTTPS://EXAMPLE.COM/A" << QUrl("https://example.com/A");
    QTest::newRow("中文") << "https://example.com/菜单" << QUrl("https://example.com/菜单");
    QTest::newRow("前后有空白") << " https://example.com/a\n" << QUrl("https://example.com/a");
}

void CaptureTest::qrLinkCanBeOpened()
{
    QFETCH(QString, text);
    QFETCH(QUrl, url);
    FakeBrowser browser;
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    QCOMPARE(qrButtons(), QStringList({"复制", "打开链接"}));
    QGuiApplication::clipboard()->setText("原来的内容");
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(qrCard(), "打开链接");
    QCOMPARE(browser.opened, QList{url});
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible());
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");

    // 链接也可以只复制，和二维码里的一字不差。
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    clickButton(qrCard(), "复制");
    QCOMPARE(QGuiApplication::clipboard()->text(), text);
    QCOMPARE(browser.opened.size(), 1);
}

void CaptureTest::longQrContentCanBeScrolled()
{
    QStringList lines;
    for (int i = 1; i <= 80; ++i)
        lines.append(QString("第 %1 行").arg(i));
    const QString text = lines.join('\n');
    openWithSelection(qrFrame({{{300, 200}, text}}));
    QVERIFY(openQrCard({300, 200}));
    const QRect card = qrCard()->geometry();
    QVERIFY(card.height() <= kScreenSize.height() / 2);
    auto *shownText = qrCard()->findChild<QTextEdit *>();
    QScrollBar *bar = shownText->verticalScrollBar();
    QCOMPARE(bar->value(), 0);
    turnWheel(m_overlay, shownText->mapTo(m_overlay, QPoint(5, 5)), -3);
    QVERIFY(bar->value() > 0);
    // 能滚到最后一行。
    const int bottom = bar->maximum() + shownText->viewport()->height();
    QVERIFY(std::abs(bottom - shownText->document()->size().height()) <= 1);
    // 下一次从头显示。
    hover(m_overlay, {500, 350});
    QVERIFY(openQrCard({300, 200}));
    QCOMPARE(bar->value(), 0);
    clickButton(qrCard(), "复制");
    QCOMPARE(QGuiApplication::clipboard()->text(), text);
}

// 内容和按钮的底色不同，看得出哪些是二维码里的文字。
void CaptureTest::qrContentStandsOutFromButtons()
{
    openWithSelection(qrFrame({{{300, 200}, "https://example.com"}}));
    QVERIFY(openQrCard({300, 200}));
    const QImage card = qrCard()->grab().toImage();
    const auto colorAt = [&](const QWidget *widget, const QPoint &pos) {
        return card.pixelColor(widget->mapTo(qrCard(), pos) * card.devicePixelRatio());
    };
    // 文字和图标旁边的空白。
    const auto *content = qrCard()->findChild<QTextEdit *>();
    const QColor contentColor = colorAt(content, {-3, content->height() / 2});
    QCOMPARE(colorAt(content, {content->width() + 3, content->height() / 2}), contentColor);
    for (const QToolButton *button : qrCard()->findChildren<QToolButton *>())
        QVERIFY(colorAt(button, {2, button->height() / 2}) != contentColor);
}

// 圆点不影响对选区的操作。
void CaptureTest::qrMarkerLeavesSelectionUsable()
{
    const QPoint code(300, 200);
    openWithSelection(qrFrame({{code, "你好"}}));
    QVERIFY(openQrCard(code));
    drag(m_overlay, code, code + QPoint(20, 10));
    QCOMPARE(m_overlay->selection(), kSelection.translated(20, 10));
    QVERIFY(openQrCard(code));
    // 点面板里的空白没有反应。
    const QImage image = exported();
    QTest::mouseClick(qrCard(), Qt::LeftButton, {}, {2, 2});
    QTest::mouseClick(qrCard(), Qt::RightButton, {}, {2, 2});
    QVERIFY(qrCard());
    QCOMPARE(m_overlay->selection(), kSelection.translated(20, 10));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    doubleClick(m_overlay, code);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
}

// 圆点不能挡住要画标注的地方。
void CaptureTest::qrMarkersHideWhileAnnotating()
{
    const QPoint code(300, 200);
    openWithSelection(qrFrame({{code, "你好"}}));
    QVERIFY(openQrCard(code));
    QTest::keyClick(m_overlay, Qt::Key_3);
    QCOMPARE(openedTool(), "矩形");
    QVERIFY(!qrCard());
    QCOMPARE(qrMarkers(), QList<QPoint>());
    const QImage before = exported();
    drag(m_overlay, code, code + QPoint(80, 60));
    QVERIFY(exported() != before);
    hover(m_overlay, code);
    QVERIFY(!qrCard());
    closeTool();
    QCOMPARE(qrMarkers(), QList{code});
    QVERIFY(openQrCard(code));
}

// 选区铺满屏幕时工具栏在选区里，可能盖住圆点。鼠标在工具栏上时不显示二维码的内容。
void CaptureTest::toolbarCoversQrMarker()
{
    const auto selectScreen = [this](const platform::ScreenFrame &frame) {
        open({frame});
        // QTest 把 (0, 0) 当成没有指定位置。
        drag(m_overlay, {1, 1}, {kScreenSize.width(), kScreenSize.height()});
    };
    const auto shownToolbar = [this] {
        const QRect inner = toolbar()->geometry().adjusted(8, 8, -8, -8);
        return shown().copy(QRect(inner.topLeft() * kScale, inner.size() * kScale));
    };
    selectScreen(plainFrame());
    const QPoint covered(toolbar()->geometry().center().x(), toolbar()->y() + 12);
    const QImage before = shownToolbar();
    selectScreen(qrFrame({{covered, "你好"}}));
    QTRY_COMPARE(qrMarkers(), QList{covered});
    QCOMPARE(difference(shownToolbar(), before), "");
    hover(m_overlay, covered);
    QVERIFY(!qrCard());
}

// 长截图停下来以后，翻到二维码那里才有圆点，圆点跟着内容移动。
void CaptureTest::qrMarkersFollowLongCapture()
{
    ScrollingPage page({1360, 4000});
    // 滚动之后，第二个二维码停在第一个原来的位置。
    drawQr(&page.page, {360, 360}, "第一个");
    drawQr(&page.page, {360, 2060}, QString("很长\n").repeated(80));
    const QPoint code = ScrollingPage::kArea.topLeft() + QPoint(360, 360) / kScale;
    startLongCapture(page);
    page.scrollTo({0, 1700});
    stoppedLongCapture();
    QVERIFY(openQrCard(code));
    QVERIFY(qrText().startsWith("很长"));
    // 在面板上滚动只滚动里面的文字，到头以后也不翻看长图。
    const auto *shownText = qrCard()->findChild<QTextEdit *>();
    const QPoint onText = shownText->mapTo(m_overlay, QPoint(5, 5));
    for (int i = 0; i < 40; ++i)
        turnWheel(m_overlay, onText, 3);
    turnWheel(m_overlay, qrCard()->mapTo(m_overlay, QPoint(2, 2)), 3);
    QVERIFY(qrCard());
    QCOMPARE(qrMarkers(), QList{code});

    // 翻看长图，圆点跟着内容移动，内容面板收起。
    turnWheel(m_overlay, {500, 350}, 1);
    QVERIFY(!qrCard());
    QCOMPARE(qrMarkers(), QList{code + QPoint(0, 60)});
    turnWheel(m_overlay, {500, 350}, 20);
    QCOMPARE(qrMarkers(), QList{code});
    QVERIFY(openQrCard(code));
    QCOMPARE(qrText(), "第一个");
}

// 截图时的面板和菜单在深色外观下是深色的，上面的图标、文字和控件仍然看得清。选了浅色时，系统是深色外观也不变。
void CaptureTest::panelsFollowAppearance()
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
        QList<QRect> parts;
        QList<QRect> icons;
        for (const QWidget *widget : panel->findChildren<QWidget *>()) {
            const bool isPart = qobject_cast<const QToolButton *>(widget) || qobject_cast<const QLabel *>(widget)
                || qobject_cast<const QLineEdit *>(widget) || qobject_cast<const QTextEdit *>(widget)
                || qobject_cast<const QSlider *>(widget);
            if (!isPart || !widget->isVisible())
                continue;
            parts.append({widget->mapTo(panel, QPoint()), widget->size()});
            if (qobject_cast<const QToolButton *>(widget))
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
        for (const ToolSpec &spec : toolSpecs()) {
            QVERIFY(openTool(spec));
            // 有的样式不能调粗细，滑杆和数值是停用的。
            for (qsizetype i = 0; i < spec.variants.size(); ++i) {
                if (spec.variants.size() > 1)
                    QTest::mouseClick(variantButtons()[i], Qt::LeftButton);
                add(spec.name + spec.variants[i].name, propertyBar());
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
    };
    openAll();
    if (QTest::currentTestFailed())
        return;
    const auto light = std::move(panels);

    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    chooseAppearance("浅色");
    openAll();
    QCOMPARE(panels.size(), light.size());
    QStringList problems;
    for (size_t i = 0; i < panels.size(); ++i) {
        if (const QString text = difference(panels[i].image, light[i].image); !text.isEmpty())
            problems.append(panels[i].name + "：" + text);
    }

    chooseAppearance("跟随系统");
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
        // 图标只换颜色，形状不变：浅色时暗的地方现在是亮的，差不多一样多。边缘半透明的像素可能算进任何一边。
        for (qsizetype j = 0; j < icons.size(); ++j) {
            const QList<int> now = shades(image, icons[j]);
            const QList<int> before = shades(light[i].image, light[i].icons[j]);
            const auto dark = std::ranges::upper_bound(before, (before.first() + before.last()) / 2) - before.begin();
            const auto bright = now.end() - std::ranges::upper_bound(now, (now.first() + now.last()) / 2);
            if (std::abs(dark - bright) > now.size() / 10)
                problems.append(QString("%1里第 %2 个图标变了样：%3 个像素，浅色时是 %4")
                                    .arg(name)
                                    .arg(j + 1)
                                    .arg(bright)
                                    .arg(dark));
        }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join("；")));
}

// 贴图的工具栏可以一直开着，换外观时跟着变。
void CaptureTest::openPanelsFollowAppearance()
{
    annotatePin(pinSelection(plainFrame(), QRect(300, 200, 200, 100)));
    QVERIFY(openTool(toolSpec(Tool::Text)));
    QCursor::setPos(QGuiApplication::primaryScreen()->geometry().bottomRight());
    const auto shot = [this] {
        QCoreApplication::processEvents();
        return std::pair(toolbar()->grab().toImage(), propertyBar()->grab().toImage());
    };
    const auto light = shot();
    chooseAppearance("深色");
    const auto dark = shot();
    for (const QImage &image : {dark.first, dark.second})
        QVERIFY(qGray(image.pixel(12, 2)) < 70);
    chooseAppearance("跟随系统");
    QVERIFY(shot() == light);
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    QVERIFY(shot() == dark);
}

QWidget *CaptureTest::toolTip()
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->objectName() == "toolTip" && window->isVisible())
            return window;
    }
    return nullptr;
}

QStringList CaptureTest::toolTipTexts()
{
    QStringList texts;
    if (!toolTip())
        return texts;
    for (const QLabel *label : toolTip()->findChildren<QLabel *>()) {
        if (!label->isVisible())
            continue;
        const QRect area = label->contentsRect();
        const QSize needed =
            label->fontMetrics().boundingRect(QRect(0, 0, area.width(), 1000), Qt::TextWordWrap, label->text()).size();
        const bool isComplete = needed.width() <= area.width() && needed.height() <= area.height()
            && toolTip()->rect().contains(QRect(label->mapTo(toolTip(), QPoint()), label->size()));
        texts.append(isComplete ? label->text() : "显示不全：" + label->text());
    }
    return texts;
}

// 鼠标停在按钮上，旁边显示它的名称、快捷键和说明。
void CaptureTest::toolTipsExplainButtons()
{
    // 在工具栏下面，和按钮的中间对齐，大小正好放下内容。
    const auto isBelow = [this](const QWidget *button) {
        const QRect area = onScreen(toolTip());
        return area.top() > onScreen(toolbar()).bottom()
            && std::abs(area.center().x() - onScreen(button).center().x()) <= 1
            && toolTip()->size() == toolTip()->sizeHint();
    };
    const QToolButton *arrow = buttonIn(toolbar(), "箭头");
    pointAt(arrow);
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"箭头", "1"}), kToolTipDelay);
    QVERIFY(isBelow(arrow));

    // 移到别的按钮上，马上换成它的，中间不消失，大小跟着变。
    const QToolButton *longCapture = buttonIn(toolbar(), "长截图");
    pointAt(longCapture);
    QVERIFY(toolTip());
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"长截图", "L", "滚动页面，拼成一张长图"}), 300);
    QVERIFY(isBelow(longCapture));
    const QToolButton *leave = buttonIn(toolbar(), "退出截图");
    pointAt(leave);
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"退出截图", nativeKeys("⎋")}), 300);
    QVERIFY(isBelow(leave));

    // 移到没有提示的地方就收起。
    pointAt(m_overlay);
    QTRY_VERIFY_WITH_TIMEOUT(!toolTip(), 500);

    // 只有说明，没有快捷键。
    openRecorder();
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()));
    // 离屏模式仍然把指针的移动发给已经收起的截图窗口，这里直接发给录屏的窗口。
    QTest::mouseMove(recordingBar()->window()->windowHandle(), buttonIn(recordingBar(), "GIF")->geometry().center());
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"GIF", "动图，没有声音，适合录几秒钟"}), kToolTipDelay);
}

void CaptureTest::toolTipsGetOutOfTheWay_data()
{
    QTest::addColumn<std::function<void(CaptureTest *)>>("act");
    const auto add = [](const char *name, const std::function<void(CaptureTest *)> &act) {
        QTest::newRow(name) << act;
    };
    add("点击", [](CaptureTest *test) { test->clickButton(test->toolbar(), "箭头"); });
    add("按键", [](CaptureTest *test) { QTest::keyClick(test->m_overlay, Qt::Key_3); });
    add("滚动", [](CaptureTest *test) { turnWheel(test->m_overlay, {300, 200}, 1); });
    add("截图结束", [](CaptureTest *test) { test->m_session.reset(); });
}

// 开始操作以后，提示马上收起，不挡着画面。
void CaptureTest::toolTipsGetOutOfTheWay()
{
    QFETCH(const std::function<void(CaptureTest *)>, act);
    pointAt(m_overlay);
    pointAt(buttonIn(toolbar(), "箭头"));
    QTRY_VERIFY_WITH_TIMEOUT(toolTip(), kToolTipDelay);
    act(this);
    QVERIFY(!toolTip());
}

// 提示不挡住打开的二级菜单，也不超出屏幕。
void CaptureTest::toolTipsKeepPanelsVisible()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    pointAt(buttonIn(toolbar(), "保存"));
    QTRY_VERIFY_WITH_TIMEOUT(toolTip(), kToolTipDelay);
    QVERIFY(onScreen(toolTip()).bottom() < onScreen(toolbar()).top());
    pointAt(propertyBar()->findChild<QToolButton *>("brush"));
    QTRY_VERIFY_WITH_TIMEOUT(onScreen(toolTip()).top() > onScreen(propertyBar()).bottom(), kToolTipDelay);

    // 画面分别在屏幕的最下面和最上面。选区很矮时，工具栏上面放不下提示。
    const QRect screen = m_overlay->screen()->geometry();
    const QPoint lowest(0, screen.height() - kScreenSize.height());
    for (const auto &[origin, selection] :
         {std::pair(lowest, QRect(1, 1, 798, 598)), std::pair(QPoint(), QRect(1, 1, 300, 4)),
          std::pair(QPoint(), QRect(700, 1, 99, 4))}) {
        open({plainFrame(origin)});
        drag(m_overlay, selection.topLeft(), selection.bottomRight());
        QVERIFY(openTool(toolSpec(Tool::Rectangle)));
        for (const QAbstractButton *button :
             QList<QAbstractButton *>{buttonIn(toolbar(), "箭头"), buttonIn(toolbar(), "复制"),
                                      variantButtons().first(), colorButtons().last()}) {
            // 工具栏的提示可能盖住二级菜单，真实系统里鼠标能穿过它，离屏模式不能，先等它收起。
            pointAt(m_overlay);
            QTRY_VERIFY_WITH_TIMEOUT(!toolTip(), kToolTipDelay);
            pointAt(button);
            const QString name = button->toolTip().section(u'\t', 0, 0);
            QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts().value(0), name, kToolTipDelay);
            QVERIFY2(screen.contains(onScreen(toolTip())), qPrintable(name));
        }
    }
}

// 说明太长时换行，每个字都看得到。
void CaptureTest::toolTipsShowWholeText()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    const auto *smartMosaic = propertyBar()->findChild<QToolButton *>("smartMosaic");
    pointAt(smartMosaic);
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList{smartMosaic->toolTip()}, kToolTipDelay);
    QVERIFY(toolTip()->width() <= 320);

    // 名字中间没有可以换行的地方，也不当作网页的标签。
    const QString folder = QDir::toNativeSeparators("/录屏/<b>") + QString("a").repeated(60);
    QSettings().setValue("recording/directory", folder);
    openSettingsPage("录屏");
    pointAt(m_settings->findChild<QLabel *>("recordingDirectory"));
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList{folder}, kToolTipDelay);
    QCOMPARE(toolTip()->findChild<QLabel *>()->textFormat(), Qt::PlainText);
}

void CaptureTest::toolTipsFollowAppearance()
{
    const auto background = [this] {
        pointAt(m_overlay);
        pointAt(buttonIn(toolbar(), "箭头"));
        return QTest::qWaitFor([] { return toolTip(); }) ? qGray(toolTip()->grab().toImage().pixel(12, 2)) : -1;
    };
    QVERIFY(background() > 200);
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    const int dark = background();
    QVERIFY(dark >= 0 && dark < 70);
}

void CaptureTest::textCanBeCopied()
{
    // 同一行里隔得远的文字用空格隔开。选区外面的文字不识别。
    openWithSelection(textFrame({
        {{120, 120}, "截图工具支持中文和 English 混排，版本 0.1.0"},
        {{120, 160}, "if (x != 0 && y >= 1) return 'ok';"},
        {{120, 200}, "名称"},
        {{400, 200}, "价格"},
        {{120, 300}, "这一行打了码"},
        {{120, 500}, "选区外面"},
    }));
    // 打码的文字不能被识别出来。
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {110, 280}, {300, 310});
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(toolbar(), "OCR 提取文字");
    // 识别需要时间，不让用户等：截图界面马上消失，前台交还给原来的程序。
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(previousAppRestored);
    QCOMPARE(finished.count(), 0);
    QVERIFY(finished.wait());
    QCOMPARE(QGuiApplication::clipboard()->text(),
             "截图工具支持中文和 English 混排，版本 0.1.0\nif (x != 0 && y >= 1) return 'ok';\n名称 价格");
}

void CaptureTest::textAtEdgesCanBeCopied_data()
{
    QTest::addColumn<QColor>("background");
    QTest::addColumn<QColor>("color");
    QTest::newRow("浅色") << QColor(Qt::white) << QColor(Qt::black);
    QTest::newRow("深色") << QColor(30, 30, 30) << QColor(Qt::white);
}

// 单击选中界面元素时，选区紧贴着文字。
void CaptureTest::textAtEdgesCanBeCopied()
{
    QFETCH(QColor, background);
    QFETCH(QColor, color);
    platform::ScreenFrame frame = plainFrame();
    frame.image.fill(background);
    QFont font(kInterfaceFont);
    font.setPixelSize(14);
    const QPoint baseline(300, 200);
    QPainter painter(&frame.image);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(baseline, "7");
    painter.end();
    open({frame});
    const QRect text = QFontMetrics(font).tightBoundingRect("7").translated(baseline);
    drag(m_overlay, text.topLeft(), text.topLeft() + QPoint(text.width(), text.height()));
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    // 没有识别到时会弹出警告，关掉它才能继续。
    QTimer::singleShot(1000, m_session.get(), [] {
        if (QWidget *warning = QApplication::activeModalWidget())
            warning->close();
    });
    clickButton(toolbar(), "OCR 提取文字");
    QVERIFY(finished.wait());
    QCOMPARE(QGuiApplication::clipboard()->text(), "7");
}

// 滚动时直接点按钮，识别整张长图。长图分段检测，切口上的文字不能漏掉或重复。
void CaptureTest::longCaptureTextCanBeCopied()
{
    ScrollingPage page({1360, 4000});
    page.page.fill(Qt::white);
    QPainter painter(&page.page);
    QFont font(kInterfaceFont);
    font.setPixelSize(28);
    painter.setFont(font);
    QStringList expected;
    for (int y = 140; y < 3600; y += 36) {
        expected.append(QString("%1 Downloads 里的照片已经整理好").arg(expected.size() + 100));
        painter.drawText(120, y, expected.last());
    }
    painter.end();
    startLongCapture(page);
    page.scrollTo({0, 3000});
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(scrollToolbar(), "OCR 提取文字");
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeStream::current);
    QVERIFY(finished.wait(20000));
    QCOMPARE(QGuiApplication::clipboard()->text().remove(' '), expected.join('\n').remove(' '));
}

void CaptureTest::blankTextCopyIsReported()
{
    QGuiApplication::clipboard()->setText("原来的内容");
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(toolbar(), "OCR 提取文字");
    appActivated = false;
    previousAppRestored = false;
    const auto warning = [] { return qobject_cast<QMessageBox *>(QApplication::activeModalWidget()); };
    QString title;
    bool inFront = false;
    QTimer timer;
    connect(&timer, &QTimer::timeout, this, [&] {
        if (!warning())
            return;
        title = warning()->text();
        // 本程序要先到前台，否则警告可能被别的窗口挡住。
        inFront = appActivated && !previousAppRestored;
        warning()->close();
    });
    timer.start(10);
    QVERIFY(finished.wait());
    QCOMPARE(title, "没有识别到文字");
    QVERIFY(inFront);
    QVERIFY(previousAppRestored);
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");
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
    setWritable(directory.path(), false);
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
    setWritable(directory.path(), true);
    QCOMPARE(warning, "无法保存截图");
    QCOMPARE(failed.count(), 1);
}

namespace {

// 保存对话框里选格式的框。
QComboBox *fileTypes(const QFileDialog *dialog)
{
    return dialog->findChild<QComboBox *>("fileTypeCombo");
}

QString fileName(const QFileDialog *dialog)
{
    return dialog->findChild<QLineEdit *>("fileNameEdit")->text();
}

} // namespace

void CaptureTest::imageCanBeSavedInEachFormat_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<QByteArray>("content");
    // 每个颜色通道最多差多少。
    QTest::addColumn<int>("tolerance");
    QTest::newRow("PNG") << "png" << QByteArray("png") << 0;
    QTest::newRow("WebP") << "webp" << QByteArray("webp") << 0;
    QTest::newRow("JPG") << "jpg" << QByteArray("jpeg") << 40;
    QTest::newRow("AVIF") << "avif" << QByteArray() << 0;
}

void CaptureTest::imageCanBeSavedInEachFormat()
{
    QFETCH(QString, suffix);
    QFETCH(QByteArray, content);
    QFETCH(int, tolerance);
    openWithSelection(gradientFrame());
    // 彩色的细线最容易在压缩时发糊。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {301, 251});
    closeTool();
    const QImage image = exported();
    QTemporaryDir directory;
    saveWith([&](QFileDialog *dialog) {
        dialog->setDirectory(directory.path());
        QTest::keyClicks(fileTypes(dialog), QTest::currentDataTag());
        QMetaObject::invokeMethod(dialog, "accept");
    });
    const QFileInfoList files = QDir(directory.path()).entryInfoList(QDir::Files);
    QCOMPARE(files.size(), 1);
    const QString path = files.first().filePath();
    // 扩展名跟着选的格式变，名字的其他部分不变。
    QVERIFY2(
        QRegularExpression("^截图 [\\d-]{10} [\\d.]{8}\\." + suffix + "$").match(files.first().fileName()).hasMatch(),
        qPrintable(path));
    QCOMPARE(QImageReader::imageFormat(path), content);
    const QImage saved = writtenAvif.isNull() ? QImage(path) : writtenAvif;
    QCOMPARE(saved.colorSpace(), image.colorSpace());
    QCOMPARE(saved.size(), image.size());
    int worst = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb from = image.pixel(x, y);
            const QRgb to = saved.pixel(x, y);
            worst = std::max({worst, std::abs(qRed(from) - qRed(to)), std::abs(qGreen(from) - qGreen(to)),
                              std::abs(qBlue(from) - qBlue(to))});
        }
    }
    QVERIFY2(worst <= tolerance, qPrintable(QString::number(worst)));
}

// 在 macOS 的对话框里换成 JPG，得到的扩展名是 jpeg。
void CaptureTest::savedJpgHasUsualSuffix()
{
    QTemporaryDir directory;
    const auto save = [&](const QString &name) {
        openWithSelection();
        saveWith([&](QFileDialog *dialog) {
            QTest::keyClicks(fileTypes(dialog), "JPG");
            // 用户同意了替换已有的文件。
            dialog->setOption(QFileDialog::DontConfirmOverwrite);
            dialog->findChild<QLineEdit *>("fileNameEdit")->setText(directory.filePath(name));
            QMetaObject::invokeMethod(dialog, "accept");
        });
        return QDir(directory.path()).entryList(QDir::Files);
    };
    QCOMPARE(save("1.5 倍.jpeg"), QStringList{"1.5 倍.jpg"});
    // 对话框没有问过要不要替换 1.5 倍.jpg，所以不能动它。
    const QString existing = directory.filePath("1.5 倍.jpg");
    QVERIFY(QFile::resize(existing, 3));
    QCOMPARE(save("1.5 倍.jpeg"), (QStringList{"1.5 倍.jpeg", "1.5 倍.jpg"}));
    QCOMPARE(QFileInfo(existing).size(), 3);
    // 同意替换 1.5 倍.jpeg 以后，换掉的就是它。
    QVERIFY(QFile::remove(existing));
    QCOMPARE(save("1.5 倍.jpeg"), QStringList{"1.5 倍.jpeg"});
}

void CaptureTest::defaultImageFormatCanBeChosen()
{
    QTemporaryDir directory;
    QString type;
    QString name;
    // 按 ⌘S，记下对话框一开始选的格式和文件名，再换成 change 保存。
    const auto saveAs = [&](const QString &change) {
        openWithSelection();
        saveWith([&](QFileDialog *dialog) {
            type = fileTypes(dialog)->currentText();
            name = fileName(dialog);
            dialog->setDirectory(directory.path());
            QTest::keyClicks(fileTypes(dialog), change);
            QMetaObject::invokeMethod(dialog, "accept");
        });
    };
    openSettingsPage("截图");
    QCOMPARE(chosenOption(), "PNG");
    saveAs("PNG");
    QVERIFY2(type.startsWith("PNG") && name.endsWith(".png"), qPrintable(type + name));

    chooseOption("截图", "WebP");
    saveAs("JPG");
    QVERIFY2(type.startsWith("WebP") && name.endsWith(".webp"), qPrintable(type + name));
    // 在对话框里换的格式只用这一次。
    saveAs("WebP");
    QVERIFY2(type.startsWith("WebP") && name.endsWith(".webp"), qPrintable(type + name));
    openSettingsPage("截图");
    QCOMPARE(chosenOption(), "WebP");
}

// 图片比格式的上限还长时不能选它，免得截好的长图存不下来。
void CaptureTest::tooLongImageIsSavedInAnotherFormat_data()
{
    QTest::addColumn<int>("height");
    // 宽和高最多 16383 像素。
    QTest::newRow("WebP") << 16400;
#ifdef Q_OS_WIN
    // Windows 版用的编码器最多 8704 像素。
    QTest::newRow("AVIF") << 8800;
#endif
}

void CaptureTest::tooLongImageIsSavedInAnotherFormat()
{
    QFETCH(int, height);
    const QString format = QTest::currentDataTag();
    chooseOption("截图", format);
    ScrollingPage page({1360, height + 600});
    startLongCapture(page);
    page.scrollTo({0, height - 600}, 400);
    QTemporaryDir directory;
    const QString path = directory.filePath("长图.png");
    QStringList types;
    QString chosen;
    saveWith([&](QFileDialog *dialog) {
        types = dialog->nameFilters();
        chosen = fileTypes(dialog)->currentText();
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(QImage(path).size(), QSize(1000, height));
    QVERIFY2(chosen.startsWith("PNG"), qPrintable(chosen));
    QVERIFY(types.filter(format).isEmpty());
    QVERIFY(!types.filter("JPG").isEmpty());
}

void CaptureTest::saveWith(const std::function<void(QFileDialog *)> &finish)
{
    // 保存对话框会一直等到用户操作，所以先安排好怎样结束它。
    QTimer::singleShot(0, this, [&] { finish(qobject_cast<QFileDialog *>(QApplication::activeModalWidget())); });
    QTest::keySequence(scrollToolbar() ? static_cast<QWidget *>(scrollToolbar()) : m_overlay, QKeySequence::Save);
}

// 截图界面整个换成那次截图完成时的样子，最后回到现在的画面。
void CaptureTest::earlierCapturesCanBeShown()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 200}, {420, 260});
    closeTool();
    const QImage first = shownBesidesLongCapture();
    const QImage firstImage = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    const QRect selection(300, 340, 200, 120);
    open({grayFrame()});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    const QImage second = shownBesidesLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_F);
    QCOMPARE(pins().size(), 1);

    // 还没有选区时就可以用。
    open({plainFrame()});
    const QImage current = shownBesidesLongCapture();
    QVERIFY(repaintsEverythingChangedBy([this] { showEarlier(); }));
    QCOMPARE(difference(shownBesidesLongCapture(), second), "");
    QCOMPARE(m_overlay->selection(), selection);
    QVERIFY(repaintsEverythingChangedBy([this] { showEarlier(); }));
    QCOMPARE(difference(shownBesidesLongCapture(), first), "");
    QCOMPARE(m_overlay->selection(), kSelection);
    // 没有更早的了。
    showEarlier();
    QCOMPARE(difference(shownBesidesLongCapture(), first), "");
    showLater();
    QCOMPARE(difference(shownBesidesLongCapture(), second), "");
    showLater();
    QCOMPARE(difference(shownBesidesLongCapture(), current), "");
    QVERIFY(!m_overlay->hasSelection());
    showLater();
    QCOMPARE(difference(shownBesidesLongCapture(), current), "");

    // 按住 Shift 也一样。
    for (const Qt::Key key : {Qt::Key_Comma, Qt::Key_Comma, Qt::Key_Period, Qt::Key_Comma})
        QTest::keyClick(m_overlay, key, Qt::ShiftModifier);
    QCOMPARE(difference(exported(), firstImage), "");
    // 当时没有截进去的也还在，可以把选区拖大。
    drag(m_overlay, kSelection.topLeft(), {10, 10});
    QCOMPARE(m_overlay->selection(), QRect(10, 10, 590, 370));
    const QImage larger = exported();
    QCOMPARE(larger.copy(0, 0, 180, 140), gradientFrame().image.copy(20, 20, 180, 140));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(QGuiApplication::clipboard()->image(), larger);

    // 刚复制的成了最近的一次，原来那次没有变。
    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), larger), "");
    showEarlier();
    showEarlier();
    QCOMPARE(difference(exported(), firstImage), "");
}

// 每种标注都能接着改，改过以后，原来那次截图不变。
void CaptureTest::earlierAnnotationsCanBeEdited()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    openWithSelection(gradientFrame());
    const QImage blank = exported();
    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    draw(spec, {200, 200}, {420, 210});
    const QImage drawn = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection();
    showEarlier();
    QCOMPARE(openedTool(), "");
    QCOMPARE(difference(exported(), drawn), "");
    const QPoint middle(310, 205);
    const auto toMiddle = [&](const QPoint &pixel) {
        return (kSelection.topLeft() + pixel / kScale - middle).manhattanLength();
    };
    const QList<QPoint> pixels = changedPixels(blank, drawn);
    const QPoint grab = kSelection.topLeft() + *std::ranges::min_element(pixels, {}, toMiddle) / kScale;
    drag(m_overlay, grab, grab + QPoint(24, 16));
    QCOMPARE(m_overlay->selection(), kSelection);
    const QImage moved = exported();
    QVERIFY(moved != drawn);
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), moved), "");
    showEarlier();
    QCOMPARE(difference(exported(), drawn), "");
    // 当时画的也可以撤销。
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), blank), "");
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), drawn), "");
}

void CaptureTest::currentCaptureIsKeptWhileBrowsing()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection(grayFrame());
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    // 写文字时，按键属于输入框。
    clickAndType({350, 200}, "文字");
    typeKeys(",.");
    QCOMPARE(textEditor()->toPlainText(), "文字,.");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage drawn = exported();
    showEarlier();
    QCOMPARE(openedTool(), "");
    QVERIFY(!canUndo());
    // 在以前的截图上画的，来回切换时也留着。
    QVERIFY(openTool(toolSpec(Tool::Ellipse)));
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage earlier = exported();
    showLater();
    QCOMPARE(openedTool(), "");
    QCOMPARE(difference(exported(), drawn), "");
    showEarlier();
    QCOMPARE(difference(exported(), earlier), "");
    showLater();
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), blank), "");

    // 正在拖动时不切换。
    pressMouse(m_overlay, {300, 200});
    tapKey(m_overlay, Qt::Key_Comma);
    releaseMouse(m_overlay);
    QCOMPARE(difference(exported(), blank), "");

    // 没有复制，以前的截图不变。
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    showEarlier();
    QVERIFY(m_overlay->hasSelection());
    QVERIFY(!canUndo());
}

// 复制、保存和固定才算截图成功。
void CaptureTest::onlyFinishedCapturesAreKept()
{
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    openWithSelection();
    saveWith([](QFileDialog *dialog) { dialog->reject(); });
    openWithSelection(textFrame({{{120, 120}, "OCR 提取文字"}}));
    QCOMPARE(recognizedText(), "OCR 提取文字");
    open({plainFrame()});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());

    openWithSelection(gradientFrame());
    const QImage image = exported();
    const QTemporaryDir directory;
    saveWith([&](QFileDialog *dialog) {
        dialog->selectFile(directory.filePath("截图.png"));
        QMetaObject::invokeMethod(dialog, "accept");
    });
    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), image), "");
}

// 放弃以前的选区以后，可以在当时的画面上重新框选。
void CaptureTest::earlierCaptureCanBeReselected()
{
    open({plainFrame()}, kWindows);
    drag(m_overlay, {20, 20}, {60, 60});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({grayFrame()});
    hover(m_overlay, {400, 300});
    const QString gray = magnifierText("color");
    showEarlier();
    QVERIFY(!magnifier(m_overlay));
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {400, 300});
    QVERIFY(!m_overlay->hasSelection());
    // 放大镜和识别的窗口都是当时的。窗口现在可能已经移走，不再查找里面的元素。
    QCOMPARE(magnifierText("color"), "#ffffff");
    QCOMPARE(brightArea(), kFrontWindow);
    hover(m_overlay, kInPost);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QCOMPARE(FakeFinder::current->count, 0);

    showLater();
    QCOMPARE(magnifierText("color"), gray);
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);
    const QRect pixels(kFrontWindow.topLeft() * kScale, kFrontWindow.size() * kScale);
    QCOMPARE(difference(exported(), plainFrame().image.copy(pixels)), "");
}

void CaptureTest::earlierLongCaptureCanBeShown()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 900});
    stoppedLongCapture();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    closeTool();
    const QImage image = exported();
    const QImage view = shownBesidesLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection();
    showEarlier();
    QCOMPARE(difference(exported(), image), "");
    QCOMPARE(difference(shownBesidesLongCapture(), view), "");
    // 现在的页面和当时的长图接不上，不能接着滚动。
    QVERIFY(!isButtonEnabled("长截图"));
    QTest::keyClick(m_overlay, Qt::Key_L);
    QVERIFY(!scrollToolbar());
    showLater();
    QVERIFY(!m_overlay->findChild<QWidget *>("scrollPreview")->isVisible());
    QCOMPARE(exported().size(), kSelection.size() * kScale);
    QVERIFY(isButtonEnabled("长截图"));

    // 没有滚动过的长图可以放弃，露出当时整块屏幕的画面。
    page.scroll = {};
    startLongCapture(page);
    const QImage frozen = stoppedLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_Return);
    for (int i = 0; i < 2; ++i) {
        open({plainFrame()});
        showEarlier();
        QCOMPARE(difference(exported(), frozen), "");
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        variantButtons()[0]->click();
        QVERIFY(drawnOnce({200, 200, 100, 60}) != frozen);
        closeTool();
        QTest::mouseClick(m_overlay, Qt::RightButton, {}, kSelection.center());
        QVERIFY(!m_overlay->hasSelection());
        drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
        QCOMPARE(difference(exported(), frozen), "");
    }
}

// 长截图停下来以后去看以前的截图，回来还能接着滚动。
void CaptureTest::longCaptureContinuesAfterBrowsing()
{
    const QPoint origin(kScreenSize.width(), 0);
    open({plainFrame(), plainFrame(origin)});
    drag(secondOverlay(), {100, 80}, {400, 300});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    ScrollingPage page;
    open({{QRect({}, kScreenSize), page.screen()}, plainFrame(origin)});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    page.scrollTo({0, 450});
    const QImage image = stoppedLongCapture();
    // 长截图时收起了其他屏幕的窗口。
    QVERIFY(!secondOverlay()->isVisible());
    showEarlier();
    QVERIFY(secondOverlay()->isVisible());
    QVERIFY(secondOverlay()->hasSelection());
    // 放弃的是以前的选区，不是正在做的长截图。
    QTest::mouseClick(secondOverlay(), Qt::RightButton, {}, {200, 200});
    QVERIFY(!secondOverlay()->hasSelection());
    showLater();
    QCOMPARE(difference(exported(), image), "");

    clickButton(toolbar(), "长截图");
    QVERIFY(!secondOverlay()->isVisible());
    page.sendFrame();
    page.scrollTo({0, 900});
    const QImage continued = stoppedLongCapture();
    QCOMPARE(difference(continued, page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 900))), "");
}

void CaptureTest::earlierCapturesFollowScreens()
{
    const QPoint origin(kScreenSize.width(), 0);
    const auto grayScreen = makeFrame(origin, [](int, int) { return qRgb(128, 128, 128); });
    open({gradientFrame(), grayScreen});
    drag(secondOverlay(), {100, 80}, {400, 300});
    const QImage image = secondOverlay()->selectedImage();
    const QImage first = m_overlay->grab().toImage();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 两块屏幕都换成当时的画面，按键交给有选区的那块。
    open({plainFrame(), plainFrame(origin)});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(secondOverlay()->selection(), QRect(100, 80, 300, 220));
    QCOMPARE(difference(secondOverlay()->selectedImage(), image), "");
    QCOMPARE(difference(m_overlay->grab().toImage(), first), "");
    QTRY_VERIFY(secondOverlay()->isActiveWindow());

    // 那块屏幕断开以后不能回到这次截图，接回来又可以。
    open({plainFrame()});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, {100, 80}, {400, 300});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 后来才接上的屏幕一直显示现在的画面，上面没有选区。
    open({plainFrame(), grayScreen});
    const QImage second = secondOverlay()->grab().toImage();
    drag(secondOverlay(), {200, 200}, {300, 260});
    showEarlier();
    QVERIFY(m_overlay->hasSelection());
    QVERIFY(!secondOverlay()->hasSelection());
    QCOMPARE(difference(secondOverlay()->grab().toImage(), second), "");
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(difference(secondOverlay()->selectedImage(), image), "");
    showLater();
    showLater();
    QCOMPARE(secondOverlay()->selection(), QRect(200, 200, 100, 60));
}

void CaptureTest::numbersAndMaskFollowShownCapture()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({140, 200});
    clickView({220, 200});
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    dimmingSlider()->setValue(70);
    drag(m_overlay, {300, 150}, {400, 250});
    const QImage drawn = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    dimmingSlider()->setValue(20);
    showEarlier();
    QCOMPARE(difference(exported(), drawn), "");
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    QCOMPARE(dimmingSlider()->value(), 70);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "3");
    showLater();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    QCOMPARE(dimmingSlider()->value(), 20);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");

    // 回到现在的画面以后才框选，也从头开始。
    open({plainFrame()});
    showEarlier();
    showLater();
    drag(m_overlay, {100, 80}, {400, 300});
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");
}

// 识别时换了截图，识别出的位置不能用在另一张上。
void CaptureTest::browsingDiscardsSmartMosaic()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection(textFrame({{{150, 150}, "13812345678"}}));
    const QImage current = exported();
    startSmartMosaic();
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    showEarlier();
    const QImage earlier = exported();
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QCOMPARE(difference(exported(), earlier), "");
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(smartMosaicStatus(), "");
    showLater();
    QCOMPARE(difference(exported(), current), "");
}

// 占用的内存有上限，放不下时先忘掉最早的。
void CaptureTest::takeCaptures(int first, int last)
{
    for (int width = first; width <= last; ++width) {
        open({plainFrame()});
        drag(m_overlay, {100, 100}, {100 + width, 140});
        QTest::keyClick(m_overlay, Qt::Key_Return);
    }
}

QList<int> CaptureTest::rememberedCaptures()
{
    open({plainFrame()});
    QList<int> widths;
    for (showEarlier(); m_overlay->hasSelection() && !widths.endsWith(m_overlay->selection().width()); showEarlier())
        widths.append(m_overlay->selection().width());
    return widths;
}

void CaptureTest::oldestCapturesAreForgotten()
{
    takeCaptures(21, 26);
    QCOMPARE(rememberedCaptures(), (QList{26, 25, 24}));
}

void CaptureTest::historyLimitCanBeChanged()
{
    const auto openPage = [this] {
        openSettingsPage("截图");
        return m_settings->findChild<QSpinBox *>();
    };
    const auto type = [](QSpinBox *field, const QString &text) {
        QTest::mouseClick(field, Qt::LeftButton, {}, QPoint(10, field->height() / 2));
        QTest::keySequence(field, QKeySequence::SelectAll);
        QTest::keyClick(field, Qt::Key_Backspace);
        QTest::keyClicks(field, text);
    };
    const auto enter = [&](QSpinBox *field, const QString &text) {
        type(field, text);
        QTest::keyClick(field, Qt::Key_Return);
        return field->text();
    };

    takeCaptures(21, 25);
    QSpinBox *field = openPage();
    QCOMPARE(field->text(), "3 张");
    // 说明再长也不会把它挤出窗口。
    QCOMPARE(field->visibleRegion(), QRegion(field->rect()));
    // 输入 15 时，不会因为先输入的 1 丢掉以前的。
    QCOMPARE(enter(field, "15"), "15 张");
    QCOMPARE(rememberedCaptures(), (QList{25, 24, 23}));
    // 改小后马上丢掉早的，再改大也回不来。
    field = openPage();
    QCOMPARE(enter(field, "2"), "2 张");
    QCOMPARE(enter(field, "20"), "20 张");
    QCOMPARE(rememberedCaptures(), (QList{25, 24}));
    takeCaptures(31, 51);
    QList<int> recent(20);
    std::iota(recent.rbegin(), recent.rend(), 32);
    QCOMPARE(rememberedCaptures(), recent);

    // 只能是 1 到 20。
    field = openPage();
    QCOMPARE(field->text(), "20 张");
    QTest::keyClick(field, Qt::Key_Up);
    QCOMPARE(field->text(), "20 张");
    QCOMPARE(enter(field, "9999999"), "9 张");
    QCOMPARE(enter(field, "0"), "9 张");
    QCOMPARE(enter(field, {}), "9 张");
    // 没有按回车，直接关掉窗口也算。
    type(field, "3");
    m_settings->close();
    QCOMPARE(rememberedCaptures(), (QList{51, 50, 49}));
    QCOMPARE(openPage()->text(), "3 张");
}

// 恢复以后和重新框选同一个地方完全一样，画面是现在的，没有上次的标注。
void CaptureTest::lastSelectionCanBeRestored()
{
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection(gradientFrame());
    const QImage selected = shown();
    const QImage image = exported();
    QTest::keyClick(m_overlay, Qt::Key_Escape);

    QCursor::setPos(kSelection.center());
    open({gradientFrame()}, kWindows);
    QVERIFY(magnifier(m_overlay));
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    QVERIFY(repaintsEverythingChangedBy([this] { restoreSelection(); }));
    QCOMPARE(m_overlay->selection(), kSelection);
    QCOMPARE(difference(shown(), selected), "");
    QCOMPARE(difference(exported(), image), "");
    QVERIFY(!magnifier(m_overlay));
    QVERIFY(!canUndo());
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);

    // 可以接着调整，下次恢复的是调整以后的。
    drag(m_overlay, kSelection.center(), kSelection.center() + QPoint(30, 20));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    for (int i = 0; i < 2; ++i) {
        open({plainFrame()});
        restoreSelection();
        QCOMPARE(m_overlay->selection(), kSelection.translated(30, 20));
        QTest::keyClick(m_overlay, Qt::Key_Return);
    }
}

void CaptureTest::canceledSelectionIsNotRestored()
{
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    restoreSelection();
    QVERIFY(!m_overlay->hasSelection());

    drag(m_overlay, {200, 200}, {300, 260});
    QTest::keyClick(m_overlay, Qt::Key_Return);
    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    restoreSelection();
    QCOMPARE(m_overlay->selection(), QRect(200, 200, 100, 60));
}

// 手快连按几下，或者一直按着，都不会接着触发别的功能。
void CaptureTest::restoreKeyHasNoOtherUse()
{
    const QPoint origin(kScreenSize.width(), 0);
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 正在框选时不恢复。
    open({plainFrame()});
    pressMouse(m_overlay, {20, 20});
    tapKey(m_overlay, Qt::Key_Space);
    QVERIFY(!m_overlay->hasSelection());
    tapKey(m_overlay, Qt::Key_D, 40);
    tapKey(m_overlay, Qt::Key_S, 30);
    tapKey(m_overlay, Qt::Key_Space);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(20, 20, 40, 30));
    QTest::keyClick(m_overlay, Qt::Key_Escape);

    // 选区在鼠标所在的屏幕上，或者在另一块屏幕上。
    QCursor::setPos(400, 300);
    for (const bool onOther : {false, true}) {
        open({plainFrame(), plainFrame(origin)});
        CaptureOverlay *overlay = onOther ? secondOverlay() : m_overlay;
        drag(overlay, {100, 80}, {400, 300});
        QTest::keyClick(m_overlay, Qt::Key_Return);

        open({plainFrame(), plainFrame(origin)});
        m_view = overlay = onOther ? secondOverlay() : m_overlay;
        QTRY_VERIFY(m_overlay->isActiveWindow());
        tapKey(m_overlay, Qt::Key_Space);
        QTRY_VERIFY(overlay->isActiveWindow());
        const QImage restored = overlay->grab().toImage();
        tapKey(overlay, Qt::Key_Space, 3);
        for (int i = 0; i < 3; ++i)
            QTest::simulateEvent(overlay, true, Qt::Key_Space, Qt::NoModifier, " ", true);
        QCOMPARE(overlay->selection(), QRect(100, 80, 300, 220));
        QCOMPARE(openedTool(), "");
        QCOMPARE(difference(overlay->grab().toImage(), restored), "");
        QTest::keyClick(overlay, Qt::Key_Escape);
    }
}

void CaptureTest::restoredSelectionFollowsScreens()
{
    const QPoint origin(kScreenSize.width(), 0);
    QTest::keyClick(m_overlay, Qt::Key_Return);
    open({plainFrame(), plainFrame(origin)});
    const QRect selection(100, 80, 300, 220);
    drag(secondOverlay(), {100, 80}, {400, 300});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 鼠标在另一块屏幕上也可以，之后的按键交给有选区的那块。
    QCursor::setPos(400, 300);
    open({plainFrame(), plainFrame(origin)});
    QTRY_VERIFY(m_overlay->isActiveWindow());
    restoreSelection();
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(secondOverlay()->selection(), selection);
    QTRY_VERIFY(secondOverlay()->isActiveWindow());
    QTest::keyClick(m_overlay, Qt::Key_Escape);

    // 那块屏幕断开或者换了位置，改用更早的一次。
    for (const QList<platform::ScreenFrame> &frames :
         {QList{plainFrame()}, QList{plainFrame(), plainFrame({0, kScreenSize.height()})}}) {
        open(frames);
        restoreSelection();
        QCOMPARE(m_overlay->selection(), kSelection);
        QTest::keyClick(m_overlay, Qt::Key_Escape);
    }

    // 接回来又可以用。
    open({plainFrame(), plainFrame(origin)});
    restoreSelection();
    QCOMPARE(secondOverlay()->selection(), selection);
}

// 翻看以前的截图时改了选区，没有复制，恢复的仍然是上次截的。
void CaptureTest::browsingKeepsLastSelection()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame()});
    showEarlier();
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 200});
    drag(m_overlay, {20, 20}, {60, 50});
    showLater();
    restoreSelection();
    QCOMPARE(m_overlay->selection(), kSelection);
}

// 选区在另一块屏幕上时画出的标注看不见，不能带进恢复的选区。
void CaptureTest::restoredSelectionStartsBlank()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(secondOverlay(), {100, 80}, {400, 300});
    QTest::keyClick(secondOverlay(), Qt::Key_3);
    drag(m_overlay, {200, 150}, {300, 250});
    QTest::mouseClick(secondOverlay(), Qt::RightButton, {}, {200, 200});
    QVERIFY(!secondOverlay()->hasSelection());
    restoreSelection();
    QCOMPARE(m_overlay->selection(), kSelection);
    const QRect pixels(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    QCOMPARE(difference(exported(), plainFrame().image.copy(pixels)), "");
    QVERIFY(!canUndo());
}

// 恢复的是屏幕上的范围，不是整张长图。
void CaptureTest::longCaptureSelectionCanBeRestored()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 900});
    stoppedLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame()});
    restoreSelection();
    QCOMPARE(m_overlay->selection(), kSelection);
    QCOMPARE(exported().size(), kSelection.size() * kScale);
}

QString CaptureTest::openedTool() const
{
    if (!propertyBar()->isVisible())
        return {};
    for (const QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->isChecked())
            return button->defaultAction()->text();
    }
    return {};
}

void CaptureTest::shortcutsOpenEveryTool()
{
    // 数字键从 1 开始，按工具栏里的顺序。
    const QStringList names{"箭头", "直线", "矩形", "圆形", "聚光灯", "文字", "序号", "荧光笔", "马赛克"};
    QCOMPARE(names.size(), toolSpecs().size());
    for (int i = 0; i < names.size(); ++i) {
        const auto key = Qt::Key(Qt::Key_1 + i);
        QTest::keyClick(m_overlay, key);
        QCOMPARE(openedTool(), names[i]);
        // 按钮的提示里有快捷键。
        QCOMPARE(buttonIn(toolbar(), names[i])->toolTip(), names[i] + "\t" + QString::number(i + 1));
    }
    // 再按一次收起，和点按钮一样。小键盘上的数字也可以用。
    QTest::keyClick(m_overlay, Qt::Key_9, Qt::KeypadModifier);
    QCOMPARE(openedTool(), "");
    QTest::keyClick(m_overlay, Qt::Key_1);
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(canUndo());
}

void CaptureTest::shortcutsRunEveryFeature()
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

void CaptureTest::shortcutsWaitForSelection()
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

void CaptureTest::shortcutsIgnoreHeldMouse()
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

void CaptureTest::shortcutsLeaveInputsAlone()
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

void CaptureTest::heldShortcutRunsOnce()
{
    QTest::simulateEvent(m_overlay, true, Qt::Key_1, Qt::NoModifier, "1", false);
    for (int i = 0; i < 3; ++i)
        QTest::simulateEvent(m_overlay, true, Qt::Key_1, Qt::NoModifier, "1", true);
    QCOMPARE(openedTool(), "箭头");
}

void CaptureTest::shortcutsWorkWhileScrolling()
{
    // 收在下拉菜单里的工具也一样。
    for (const auto &[key, name] : {std::pair(Qt::Key_3, "矩形"), std::pair(Qt::Key_2, "直线")}) {
        startLongCapture(ScrollingPage());
        QTest::keyClick(scrollToolbar(), key);
        QVERIFY(!scrollToolbar());
        QCOMPARE(openedTool(), name);
    }
}

void CaptureTest::shortcutsWorkOnlyWhileAnnotatingPin()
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

void CaptureTest::openSettings()
{
    m_session.reset();
    m_globalShortcuts.registerAll();
    m_settings = std::make_unique<settings::SettingsWindow>(&m_globalShortcuts, m_history, m_updater.get());
    m_settings->setAttribute(Qt::WA_DeleteOnClose, false);
    platform::showInFront(m_settings.get());
    QVERIFY(QTest::qWaitForWindowActive(m_settings.get()));
}

QWidget *CaptureTest::shortcutRow(const QString &name) const
{
    for (const QLabel *label : m_settings->findChildren<QLabel *>()) {
        if (label->text() == name && label->parentWidget()->findChild<ui::ShortcutField *>())
            return label->parentWidget();
    }
    return nullptr;
}

QString CaptureTest::shownShortcut(const QString &name) const
{
    return shortcutRow(name)->findChild<ui::ShortcutField *>()->text();
}

QString CaptureTest::shortcutProblem(const QString &name) const
{
    const auto *problem = shortcutRow(name)->findChild<QLabel *>("problem");
    return problem->isVisible() ? problem->text() : QString();
}

void CaptureTest::openTab(const QString &name) const
{
    auto *tabs = m_settings->findChild<QTabBar *>();
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->tabText(i) == name)
            QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(i).center());
    }
    QCOMPARE(tabs->tabText(tabs->currentIndex()), name);
}

void CaptureTest::startChanging(const QString &name) const
{
    if (!showsShortcut(name))
        openTab(std::ranges::any_of(toolSpecs(), [&](const ToolSpec &spec) { return spec.name == name; }) ? "标注"
                                                                                                          : "截图");
    auto *field = shortcutRow(name)->findChild<ui::ShortcutField *>();
    QTest::mouseClick(field, Qt::LeftButton);
    QCOMPARE(field->text(), "按下新的快捷键");
}

void CaptureTest::changeShortcut(const QString &name, Qt::Key key, Qt::KeyboardModifiers modifiers) const
{
    startChanging(name);
    QTest::keyClick(m_settings->windowHandle(), key, modifiers);
}

void CaptureTest::shortcutCanBeChanged()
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

void CaptureTest::unusableShortcutsAreExplained_data()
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
    // 单独一个字母会让用户在别的程序里打不出这个字母。
    add("截图只有字母", "截图", Qt::Key_X, {}, "要加上 ⌘、⌃ 或 ⌥，否则会影响打字");
    add("截图只加 Shift", "截图", Qt::Key_X, Qt::ShiftModifier, "要加上 ⌘、⌃ 或 ⌥，否则会影响打字");
    add("固定上次复制的截图只有字母", "固定上次复制的截图", Qt::Key_X, {}, "要加上 ⌘、⌃ 或 ⌥，否则会影响打字");
    add("两个全局快捷键相同", "固定上次复制的截图", Qt::Key_A, global, "⌃ ⌥ A 已用于“截图”，请换一个");
    add("截图被占用", "截图", Qt::Key_X, Qt::ControlModifier, "⌘ X 不能用，可能被其他程序占用了，请换一个");
}

void CaptureTest::unusableShortcutsAreExplained()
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

void CaptureTest::shortcutCanBeCleared()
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

void CaptureTest::changingShortcutCanBeCanceled()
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

void CaptureTest::captureShortcutCanBeChanged()
{
    openSettings();
    QCOMPARE(shownShortcut("截图"), nativeKeys("⌃ ⌥ A"));
    QCOMPARE(shownShortcut("固定上次复制的截图"), nativeKeys("⌃ ⌥ V"));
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

void CaptureTest::shiftedDigitIsShownAsDigit()
{
    openSettings();
    // 按住 Shift 再按 1，系统报告的是“!”。
    changeShortcut("箭头", Qt::Key_Exclam, Qt::ShiftModifier);
    QCOMPARE(shownShortcut("箭头"), nativeKeys("⇧ 1"));
}

void CaptureTest::restoreDefaultShortcuts(const QString &choice)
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

void CaptureTest::defaultShortcutsCanBeRestored()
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

void CaptureTest::swappedGlobalShortcutsCanBeRestored()
{
    openSettings();
    const QKeySequence capture = captureCommand().defaultShortcut;
    const QKeySequence pin = pinCopiedCommand().defaultShortcut;
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("固定上次复制的截图", capture[0].key(), capture[0].keyboardModifiers());
    changeShortcut("截图", pin[0].key(), pin[0].keyboardModifiers());
    QCOMPARE(registeredShortcut(captureCommand()), pin);
    QCOMPARE(registeredShortcut(pinCopiedCommand()), capture);
    restoreDefaultShortcuts("恢复默认");
    QCOMPARE(shortcutProblem("截图"), "");
    QCOMPARE(shortcutProblem("固定上次复制的截图"), "");
    QCOMPARE(registeredShortcut(captureCommand()), capture);
    QCOMPARE(registeredShortcut(pinCopiedCommand()), pin);
}

void CaptureTest::takenDefaultGlobalShortcutIsReported()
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
    QCOMPARE(shortcutProblem("固定上次复制的截图"), "");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence());
    changeShortcut("截图", Qt::Key_F1);
    QCOMPARE(shortcutProblem("截图"), "");
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
}

void CaptureTest::changedShortcutsReachOpenPins()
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

void CaptureTest::openSettingsPage(const QString &name)
{
    openSettings();
    auto *menu = m_settings->findChild<QListWidget *>();
    const auto items = menu->findItems(name, Qt::MatchExactly);
    QCOMPARE(items.size(), 1);
    QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, menu->visualItemRect(items.first()).center());
    QVERIFY(!shortcutRow("截图")->isVisible());
}

QList<QLineEdit *> CaptureTest::ruleFields() const
{
    QList<QLineEdit *> fields = m_settings->findChildren<QLineEdit *>();
    fields.removeIf([](const QLineEdit *field) { return !field->isVisible(); });
    std::ranges::sort(fields, {},
                      [this](const QLineEdit *field) { return field->mapTo(m_settings.get(), QPoint()).y(); });
    return fields;
}

void CaptureTest::clickPushButton(const QWidget *parent, const QString &text) const
{
    for (auto *button : parent->findChildren<QPushButton *>()) {
        if (button->text() == text && button->isVisible()) {
            QTest::mouseClick(button, Qt::LeftButton);
            return;
        }
    }
    QFAIL(qPrintable("没有显示按钮：" + text));
}

void CaptureTest::addRule(const QString &rule)
{
    clickPushButton(m_settings.get(), "添加规则");
    // 光标已经在新的一行里，直接输入。
    QTest::qWait(0);
    auto *field = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    QVERIFY(field);
    QCOMPARE(field, ruleFields().last());
    QCOMPARE(field->text(), "");
    typeText(rule);
    QCOMPARE(field->text(), rule);
}

void CaptureTest::deleteRule(const QLineEdit *field) const
{
    clickPushButton(field->parentWidget(), "删除");
}

QString CaptureTest::ruleProblem(const QLineEdit *field) const
{
    const auto *problem = field->parentWidget()->findChild<QLabel *>("problem");
    if (!problem->isVisible())
        return {};
    return problem->width() >= problem->sizeHint().width() ? problem->text() : "显示不全：" + problem->text();
}

// 用户自己写的规则和内置的规则一起用。
void CaptureTest::ownRulesCoverText()
{
    openMosaicSettings();
    // 默认有一个例子。
    QCOMPARE(ruleFields().size(), 1);
    QCOMPARE(ruleFields().first()->text(), R"(工号[:：]\s*(\w+))");
    // 写错的规则不影响其他规则，前后多出的空格不算，没有匹配到的括号也不算。
    for (const QString &rule :
         {R"((没写完)", " 张小明|李雷 ", R"(工位(\d+)|设备\s*(emp-\d{6}))", R"(从(\S+)到(\S+)出差)", R"(v1\.0)"})
        addRule(rule);
    QCOMPARE(ruleFields().size(), 6);
    QTest::keySequence(m_settings.get(), QKeySequence::Close);

    struct Line {
        QString before;
        QString secret;
        QString after;
    };
    const QList<Line> lines{
        {"我的工号：", "E10086", " 已经登记好了"},
        {"负责人 ", "张小明", " 今天在公司上班"},
        {"接手的是 ", "李雷", " 明天在公司上班"},
        // 不区分大小写。
        {"借出设备 ", "EMP-204815", " 已经还给公司了"},
        // 几对括号都盖住，括号外面的留着。
        {"下周从", "上海", "到广州出差三天"},
        {"下周从上海到", "广州", "出差，一共三天"},
        {"联系邮箱 ", "zhang.wei@example.com", " 用于接收各种通知"},
    };
    const auto place = [](qsizetype line) { return QPoint(120, 110 + int(line) * 30); };
    QList<std::pair<QPoint, QString>> texts;
    for (const Line &line : lines)
        texts.append({place(texts.size()), line.before + line.secret + line.after});
    // 圆点前面加了 \，只匹配圆点。
    const QPoint version = place(texts.size());
    texts.append({version, "版本 v1x0 可以正常使用"});
    openWithSelection(textFrame(texts));
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "盖住了 9 处，漏掉的点一下补上");
    const QImage covered = exported();
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const auto &[before, secret, after] = lines[i];
        QVERIFY2(isCovered(partOf(covered, textArea(place(i), before, secret))), qPrintable(secret));
        const QRect start = textArea(place(i), {}, before.first(2));
        const QRect end = textArea(place(i), before + secret + after.chopped(3), after.last(3));
        QCOMPARE(partOf(covered, start), partOf(blank, start));
        QCOMPARE(partOf(covered, end), partOf(blank, end));
    }
    const QRect plain = textArea(version, {}, "版本 v1x0 可以正常使用");
    QCOMPARE(partOf(covered, plain), partOf(blank, plain));
}

// 规则都能删，包括默认的例子。删光以后留一个空的框，里面提示怎么写。
void CaptureTest::ownRulesCanBeDeleted()
{
    openMosaicSettings();
    const QString example = ruleFields().first()->text();
    addRule("张小明");
    deleteRule(ruleFields().first());
    QCOMPARE(ruleFields().size(), 1);
    QCOMPARE(ruleFields().first()->text(), "张小明");
    deleteRule(ruleFields().first());
    const auto isEmpty = [&] {
        const QList<QLineEdit *> fields = ruleFields();
        return fields.size() == 1 && fields.first()->text().isEmpty()
            && fields.first()->placeholderText() == "例如 " + example
            && !fields.first()->parentWidget()->findChild<QPushButton *>()->isVisible();
    };
    QTRY_VERIFY(isEmpty());
    // 已经有空的框时，添加规则就用它。
    clickPushButton(m_settings.get(), "添加规则");
    QVERIFY(isEmpty());
    QCOMPARE(QApplication::focusWidget(), ruleFields().first());

    // 重新打开以后，删掉的例子不会回来。
    openMosaicSettings();
    QVERIFY(isEmpty());
    openWithSelection(textFrame({{{120, 110}, "我的工号：E10086，负责人张小明"}}));
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "没有找到隐私信息，点文字盖住整行");

    // 在空的框里输入就是一条新规则，清空文字等于删掉。
    openMosaicSettings();
    QTest::mouseClick(ruleFields().first(), Qt::LeftButton);
    typeText("张小明");
    openMosaicSettings();
    QCOMPARE(ruleFields().first()->text(), "张小明");
    QTest::keyClick(ruleFields().first(), Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(ruleFields().first(), Qt::Key_Backspace);
    openMosaicSettings();
    QVERIFY(isEmpty());
}

#ifdef Q_OS_WIN
// 规则里的英文用 Consolas，中文和界面上的其他文字用同一种字体。
void CaptureTest::ownRulesAreEasyToRead()
{
    const auto familyOf = [](const QString &text, const QFont &font) {
        QTextLayout layout(text, font);
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        return layout.glyphRuns().first().rawFont().familyName();
    };
    openMosaicSettings();
    const QFont font = ruleFields().first()->font();
    QCOMPARE(familyOf("EMP", font), "Consolas");
    QCOMPARE(familyOf("工号", font), familyOf("工号", QApplication::font()));
}
#endif

void CaptureTest::wrongRuleIsExplained_data()
{
    QTest::addColumn<QString>("rule");
    QTest::addColumn<QString>("problem");
    QTest::newRow("星号开头") << "*@corp.cn" << "不起作用：开头不能是 *，任意内容要写成 .*";
    QTest::newRow("括号没写完") << R"(工号(\d+)" << "不起作用：第 6 个字附近写错了，看看括号是否成对";
    QTest::newRow("位置在最前面") << R"((?<=\d+)号)" << "不起作用：第 1 个字附近写错了，看看括号是否成对";
    QTest::newRow("两边有斜杠") << R"(/EMP-\d{6}/)" << "两边不用加 /，只写中间的部分";
    QTest::newRow("斜杠后面有选项") << R"(/a\/b/gi)" << "两边不用加 /，只写中间的部分";
    QTest::newRow("正常的路径") << R"(/Users/\w+/)" << "";
    QTest::newRow("正常的规则") << R"(EMP-\d{6})" << "";
}

// 规则写错了，写完时在下面说明，再改就收起。
void CaptureTest::wrongRuleIsExplained()
{
    QFETCH(QString, rule);
    QFETCH(QString, problem);
    openMosaicSettings();
    addRule(rule);
    QLineEdit *field = ruleFields().last();
    // 还在输入时不打扰。
    QCOMPARE(ruleProblem(field), "");
    QTest::keyClick(field, Qt::Key_Return);
    QCOMPARE(ruleProblem(field), problem);
    QTest::keyClick(field, Qt::Key_End);
    QTest::keyClicks(field, "x");
    QCOMPARE(ruleProblem(field), "");
    QTest::keyClick(field, Qt::Key_Backspace);
    // 点空白处也算写完。
    QTest::mouseClick(m_settings.get(), Qt::LeftButton, {}, m_settings->rect().bottomLeft() + QPoint(3, -3));
    QCOMPARE(ruleProblem(field), problem);
    // 重新打开设置时，写错的规则还在，问题也还显示着。
    openMosaicSettings();
    QCOMPARE(ruleFields().last()->text(), rule);
    QCOMPARE(ruleProblem(ruleFields().last()), problem);
}

// 规则很多时可以滚动，刚添加的一行自动露出来。
void CaptureTest::ownRulesScrollIntoView()
{
    openMosaicSettings();
    const QSize size = m_settings->size();
    for (int i = 0; i < 20; ++i) {
        addRule(QString("规则%1").arg(i));
        const QLineEdit *field = ruleFields().last();
        QCOMPARE(field->visibleRegion().boundingRect(), field->rect());
    }
    QCOMPARE(m_settings->size(), size);
    const auto areas = m_settings->findChildren<QScrollArea *>();
    const QScrollArea *area = *std::ranges::find_if(areas, &QWidget::isVisible);
    QVERIFY(area->widget()->height() > area->viewport()->height());
    QVERIFY(area->widget()->width() <= area->viewport()->width());
}

// 左边选一类设置，右边再按标签页分开，不排成很长的一列。
void CaptureTest::settingsAreGrouped()
{
    openSettings();
    const auto *menu = m_settings->findChild<QListWidget *>();
    QCOMPARE(menu->count(), 7);
    QCOMPARE(menu->currentItem()->text(), "快捷键");
    QVERIFY(menu->mapTo(m_settings.get(), menu->rect().topRight()).x()
            < shortcutRow("截图")->mapTo(m_settings.get(), QPoint()).x());

    const QSize size = m_settings->size();
    const auto shows = [this](bool capture, bool tools) {
        return std::ranges::all_of(
                   QStringList{"截图", "固定上次复制的截图", "长截图", "固定在屏幕", "OCR 提取文字", "保存", "复制"},
                   [&](const QString &name) { return showsShortcut(name) == capture; })
            && std::ranges::all_of(toolSpecs(),
                                   [&](const ToolSpec &spec) { return showsShortcut(spec.name) == tools; });
    };
    QVERIFY(shows(true, false));
    openTab("标注");
    QVERIFY(shows(false, true));
    openTab("截图");
    QVERIFY(shows(true, false));
    QCOMPARE(m_settings->size(), size);
}

void CaptureTest::switchingTabCancelsChange()
{
    openSettings();
    changeShortcut("长截图", Qt::Key_1);
    QVERIFY(!shortcutProblem("长截图").isEmpty());
    openTab("标注");
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    // 切换以后按的键不会改掉任何快捷键。
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_J);
    for (const ToolSpec &spec : toolSpecs())
        QCOMPARE(shownShortcut(spec.name), spec.defaultShortcut.toString(QKeySequence::NativeText));
    openTab("截图");
    QCOMPARE(shownShortcut("长截图"), "L");
    QCOMPARE(shortcutProblem("长截图"), "");
}

void CaptureTest::settingsFitOnScreen()
{
    openSettings();
    const QRect usable = m_settings->screen()->availableGeometry();
    QVERIFY(usable.contains(m_settings->frameGeometry()));
    const QSize size = m_settings->size();
    for (const auto &[tab, last] : {std::pair("截图", "复制"), std::pair("标注", "马赛克")}) {
        openTab(tab);
        const auto areas = m_settings->findChildren<QScrollArea *>();
        QScrollArea *area = *std::ranges::find_if(areas, &QWidget::isVisible);
        // 平时不用滚动，在下面显示一行说明时也不用。
        m_settings->resize(size);
        QCoreApplication::processEvents();
        startChanging(last);
        QTest::keyClick(m_settings->windowHandle(), Qt::Key_W);
        QVERIFY(!shortcutProblem(last).isEmpty());
        QCoreApplication::processEvents();
        QVERIFY(area->widget()->height() <= area->viewport()->height());
        // 窗口很矮时可以滚动到最后一项，不需要左右滚动。
        m_settings->resize(m_settings->minimumSize());
        QCoreApplication::processEvents();
        QVERIFY(area->widget()->height() > area->viewport()->height());
        QVERIFY(area->widget()->width() <= area->viewport()->width());
        area->ensureWidgetVisible(shortcutRow(last));
        QVERIFY(!shortcutRow(last)->visibleRegion().isEmpty());
    }
}

void CaptureTest::chooseOption(const QString &page, const QString &name)
{
    openSettingsPage(page);
    for (auto *button : m_settings->findChildren<QRadioButton *>()) {
        if (button->text() == name)
            QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
    }
    QCOMPARE(chosenOption(), name);
}

QString CaptureTest::chosenOption() const
{
    QStringList chosen;
    for (const auto *button : m_settings->findChildren<QRadioButton *>()) {
        if (button->isVisible() && button->isChecked())
            chosen.append(button->text());
    }
    return chosen.join("、");
}

void CaptureTest::appearanceCanBeChosen()
{
    const auto isDark = [this] {
        // 窗口等到事件循环才换颜色。
        QCoreApplication::processEvents();
        const QImage window = m_settings->grab().toImage();
        return qGray(window.pixel(window.width() - 5, window.height() - 5)) < 100;
    };
    // 默认跟随系统，系统换了就跟着换。
    openSettingsPage("外观");
    QCOMPARE(chosenOption(), "跟随系统");
    QVERIFY(!isDark());
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    QVERIFY(isDark());

    // 选好马上生效，不再跟着系统换。
    chooseAppearance("浅色");
    QVERIFY(!isDark());
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
    chooseAppearance("深色");
    QVERIFY(isDark());

    // 重新打开设置、重新启动 Stasis 以后还是选好的外观。
    openSettingsPage("外观");
    QCOMPARE(chosenOption(), "深色");
    QGuiApplication::styleHints()->unsetColorScheme();
    QVERIFY(!isDark());
    ui::applySavedColorScheme();
    QVERIFY(isDark());

    chooseAppearance("跟随系统");
    QVERIFY(!isDark());
    openSettingsPage("外观");
    QCOMPARE(chosenOption(), "跟随系统");
}

QCheckBox *CaptureTest::openLoginOption()
{
    openSettingsPage("通用");
    return settingsOption("开机时自动启动");
}

QCheckBox *CaptureTest::settingsOption(const QString &name) const
{
    for (QCheckBox *option : m_settings->findChildren<QCheckBox *>()) {
        if (option->text() == name && option->isVisible())
            return option;
    }
    return nullptr;
}

void CaptureTest::openingAtLoginCanBeChosen()
{
    const auto click = [](QCheckBox *button) {
        QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
    };
    QCheckBox *button = openLoginOption();
    QCOMPARE(button->text(), "开机时自动启动");
    QVERIFY(!button->isChecked());
    click(button);
    QVERIFY(button->isChecked());
    QCOMPARE(loginItemState, platform::LoginItem::On);
    button = openLoginOption();
    QVERIFY(button->isChecked());
    click(button);
    QVERIFY(!button->isChecked());
    QCOMPARE(loginItemState, platform::LoginItem::Off);

    // 设置窗口开着时，在系统设置里打开，回来以后显示的跟着变。
    QWindowSystemInterface::handleApplicationStateChanged<QWindowSystemInterface::SynchronousDelivery>(
        Qt::ApplicationInactive);
    loginItemState = platform::LoginItem::On;
    QWindowSystemInterface::handleApplicationStateChanged<QWindowSystemInterface::SynchronousDelivery>(
        Qt::ApplicationActive);
    QVERIFY(button->isChecked());
}

void CaptureTest::openingAtLoginMayFail()
{
    QCheckBox *button = openLoginOption();
    // 点一下勾选框，在弹出的提示里点 choice，返回提示的内容。
    const auto clickAndAnswer = [&](const QString &choice) {
        QString shown;
        answerDialogs({[&](QDialog *dialog) {
            auto *box = qobject_cast<QMessageBox *>(dialog);
            shown = box->text() + box->informativeText();
            clickPushButton(box, choice);
        }});
        QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
        return shown;
    };
    // 在系统设置里关掉过，只能到那里打开。
    loginItemDenied = true;
    QVERIFY(clickAndAnswer("取消").contains("系统设置"));
    QVERIFY(!button->isChecked());
    QVERIFY(!accessSettingsOpened);
    clickAndAnswer("打开系统设置");
    QVERIFY(!button->isChecked());
    QVERIFY(accessSettingsOpened);

    loginItemState = platform::LoginItem::Off;
    loginItemError = "签名无效";
    QVERIFY(clickAndAnswer("好").contains("签名无效"));
    QVERIFY(!button->isChecked());
}

// 界面上不出现只有另一个系统才有的键和说法。
void CaptureTest::wordingSuitsTheSystem()
{
#ifdef Q_OS_WIN
    const QRegularExpression foreign("[⌘⌃⌥⇧]|菜单栏|程序坞|访达|登录项");
#else
    const QRegularExpression foreign("Ctrl|Alt|Shift|任务栏");
#endif
    const auto check = [&] {
        for (const QWidget *widget : QApplication::allWidgets()) {
            QStringList texts{widget->toolTip()};
            if (const auto *label = qobject_cast<const QLabel *>(widget))
                texts.append(label->text());
            if (const auto *button = qobject_cast<const QAbstractButton *>(widget))
                texts.append(button->text());
            for (const QString &text : std::as_const(texts))
                QVERIFY2(!text.contains(foreign), qPrintable(text));
        }
    };
    open({plainFrame()});
    hover(m_overlay, {30, 20});
    QVERIFY(magnifierText("originHint").startsWith("P"));
    check();
    openRecorder();
    check();
    openSettings();
    check();

    // 自动启动被系统关掉时，提示里说的位置也要对得上。
    loginItemDenied = true;
    QCheckBox *button = openLoginOption();
    answerDialogs({[&](QDialog *dialog) {
        check();
        clickPushButton(dialog, "取消");
    }});
    QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
}

void CaptureTest::settingsAreReadable_data()
{
    QTest::addColumn<QString>("appearance");
    for (const char *appearance : {"浅色", "深色"})
        QTest::newRow(appearance) << appearance;
}

// 图标、文字和按键的框在浅色和深色外观下都看得清。
void CaptureTest::settingsAreReadable()
{
    QFETCH(QString, appearance);
    chooseAppearance(appearance);
    // 窗口打开时鼠标不在它上面。
    QCursor::setPos(QGuiApplication::primaryScreen()->geometry().bottomRight());
    openSettings();
    openTab("标注");
    // 看得出现在是哪个标签页。
    const auto *tabs = m_settings->findChild<QTabBar *>();
    const QImage tabsImage = m_settings->grab(QRect(tabs->mapTo(m_settings.get(), QPoint()), tabs->size())).toImage();
    const auto tabColor = [&](int index) {
        return tabsImage.pixelColor(tabs->tabRect(index).center() - QPoint(40, 0));
    };
    QVERIFY(std::abs(qGray(tabColor(0).rgb()) - qGray(tabColor(1).rgb())) >= 15);
    const QImage image = shortcutRow("箭头")->grab().toImage();
    // 鼠标停在按键的框上时底色变化，看得出可以点。
    auto *field = shortcutRow("箭头")->findChild<ui::ShortcutField *>();
    QCursor::setPos(field->mapToGlobal(field->rect().center()));
    QTRY_VERIFY(field->grab().toImage().pixelColor(12, 12) != image.pixelColor(field->pos() + QPoint(12, 12)));
    startChanging("直线");
    const QImage recording = shortcutRow("直线")->grab().toImage();

    const auto darkness = [](const QColor &color) { return qGray(color.rgb()); };
    const int height = image.height();
    // 图标在最左边，名称在中间，按键的框在最右边。
    for (const QRect &part :
         {QRect(0, 0, 40, height), QRect(44, 0, 40, height), QRect(image.width() - 140, 0, 130, height)}) {
        const QColor plain = image.pixelColor(part.center().x(), 2);
        int contrast = 0;
        for (int y = part.top(); y <= part.bottom(); ++y) {
            for (int x = part.left(); x <= part.right(); ++x)
                contrast = std::max(contrast, std::abs(darkness(image.pixelColor(x, y)) - darkness(plain)));
        }
        QVERIFY2(contrast > 120, qPrintable(QString::number(contrast)));
    }
    QVERIFY(recording.pixelColor(0, 2) == image.pixelColor(0, 2));
}

void CaptureTest::closingSettingsLeavesFront()
{
    openSettings();
    frontLeft = false;
    QTest::keySequence(m_settings.get(), QKeySequence::Close);
    QVERIFY(!m_settings->isVisible());
    QVERIFY(frontLeft);
}

namespace {

const QByteArray kPackage = "新版本的安装包";
// 安装包的文件名在版本号后面的部分，这个系统的和另一个系统的。
#ifdef Q_OS_WIN
const QString kPackageEnding = "-Setup.exe";
const QString kForeignPackageEnding = ".dmg";
#else
const QString kPackageEnding = ".dmg";
const QString kForeignPackageEnding = "-Setup.exe";
#endif

// GitHub 对“最新的 Release”的回答，只留下用到的内容。
platform::HttpResponse latestRelease(const QString &tag, const QString &notes = {},
                                     const QString &packageState = "uploaded",
                                     const QStringList &endings = {kForeignPackageEnding, kPackageEnding})
{
    const QString version = tag.mid(1);
    const QByteArray hash = QCryptographicHash::hash(kPackage, QCryptographicHash::Sha256).toHex();
    const auto asset = [&](const QString &name) {
        return QJsonObject{
            {"name", name},
            {"state", packageState},
            {"size", 200},
            {"digest", "sha256:" + QString::fromLatin1(hash)},
            {"browser_download_url", "https://github.com/lainbo/stasis/releases/download/" + tag + "/" + name},
        };
    };
    QJsonArray assets{asset("Source.zip")};
    for (const QString &ending : endings)
        assets.append(asset("Stasis-" + version + ending));
    const QJsonObject release{{"tag_name", tag}, {"body", notes}, {"assets", assets}};
    return {.status = 200, .body = QJsonDocument(release).toJson()};
}

QUrl packageUrl(const QString &version)
{
    return "https://github.com/lainbo/stasis/releases/download/v" + version + "/Stasis-" + version + kPackageEnding;
}

// 下载完，并且准备好了。
void finishDownload()
{
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    FakeInstaller::finish();
}

} // namespace

template <typename T> T *CaptureTest::updateControl(const QString &name) const
{
    const auto *page = m_settings->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly)->currentWidget();
    for (T *control : page->findChildren<T *>(name)) {
        if (control->isVisible())
            return control;
    }
    return nullptr;
}

QStringList CaptureTest::clippedUpdateTexts() const
{
    // 刚换过文字时，布局还没有调整。
    QCoreApplication::sendPostedEvents();
    QStringList clipped;
    for (const auto *label : m_settings->findChildren<QLabel *>()) {
        if (label->isVisible()
            && (label->wordWrap() ? label->heightForWidth(label->width()) > label->height()
                                  : label->sizeHint().width() > label->width()))
            clipped.append(label->text());
    }
    return clipped;
}

QString CaptureTest::updateProblem() const
{
    const auto *problem = updateControl<QLabel>("problem");
    return problem ? problem->text() : QString();
}

void CaptureTest::clickUpdateOption(const QString &name) const
{
    QCheckBox *option = settingsOption(name);
    QVERIFY2(option, qPrintable("没有显示选项：" + name));
    QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(10, option->height() / 2));
}

void CaptureTest::turnOffAutomaticUpdates()
{
    openUpdates();
    clickUpdateOption("自动下载更新");
}

void CaptureTest::offerUpdate()
{
    turnOffAutomaticUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
}

void CaptureTest::latestVersionIsReported_data()
{
    QTest::addColumn<QString>("current");
    QTest::addColumn<platform::HttpResponse>("response");
    QTest::newRow("版本相同") << "0.1.0" << latestRelease("v0.1.0");
    QTest::newRow("发布的更旧") << "0.10.0" << latestRelease("v0.9.0");
    QTest::newRow("还没有发布过") << "0.1.0" << platform::HttpResponse{.status = 404, .body = R"({"status": "404"})"};
}

void CaptureTest::latestVersionIsReported()
{
    QFETCH(QString, current);
    QFETCH(platform::HttpResponse, response);
    QCoreApplication::setApplicationVersion(current);
    openUpdates();
    QVERIFY(std::ranges::any_of(m_settings->findChildren<QLabel *>(), [&](const QLabel *label) {
        return label->isVisible() && label->text() == "当前版本 " + current;
    }));
    QCOMPARE(updateStatus(), "点“检查更新”，看看有没有新版本");

    clickPushButton(m_settings.get(), "检查更新");
    QCOMPARE(FakeHttpRequest::current->url, QUrl("https://api.github.com/repos/lainbo/stasis/releases/latest"));
    QCOMPARE(updateStatus(), "正在检查…");
    QVERIFY(!updateControl<QPushButton>("check")->isEnabled());
    FakeHttpRequest::answer(response);
    QCOMPARE(updateStatus(), "已经是最新版本");
    QCOMPARE(updateProblem(), "");
    QVERIFY(updateControl<QPushButton>("check")->isEnabled());
    QVERIFY(!updateControl<QPushButton>("update"));
    QVERIFY(!updateControl<QTextEdit>());
    QCOMPARE(m_updater->newVersion(), "");
}

// 启动时自动检查，菜单栏里的菜单和设置里都看得到新版本。
void CaptureTest::newVersionIsOffered()
{
    QCoreApplication::setApplicationVersion("0.9.0");
    turnOffAutomaticUpdates();
    m_settings->close();
    QCOMPARE(m_updater->newVersion(), "");
    FakeHttpRequest::answer(latestRelease("v0.10.0", "## 新增\r\n\r\n- 录屏时**菜单栏图标**会变化\r\n- 修复一些问题"));
    // 菜单栏里的菜单用它显示“更新到 0.10.0…”，点了打开设置里的这一页。
    QCOMPARE(m_updater->newVersion(), "0.10.0");
    openSettings();
    m_settings->showUpdates();
    QCOMPARE(m_settings->findChild<QListWidget *>()->currentItem()->text(), "更新");
    QCOMPARE(updateStatus(), "有新版本 0.10.0");
    QCOMPARE(updateControl<QTextEdit>()->toPlainText(), "新增\n录屏时菜单栏图标会变化\n修复一些问题");
    QVERIFY(updateControl<QPushButton>("update"));

    // 已经打开的设置窗口也会更新。
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("v0.11.0"));
    QCOMPARE(updateStatus(), "有新版本 0.11.0");
    QVERIFY(!updateControl<QTextEdit>());
}

void CaptureTest::failedCheckIsExplained_data()
{
    QTest::addColumn<platform::HttpResponse>("response");
    QTest::addColumn<QString>("problem");
    QTest::newRow("没有联网") << platform::HttpResponse{.error = "似乎已断开与互联网的连接。"}
                              << "检查失败：似乎已断开与互联网的连接。";
    // 同一个网络里每小时最多查 60 次。
    QTest::newRow("查得太多") << platform::HttpResponse{.status = 403, .body = R"({"message": "rate limit"})"}
                              << "检查失败：GitHub 返回错误 403，过一会儿再试";
    QTest::newRow("安装包还没传完") << latestRelease("v0.2.0", {}, "open")
                                    << "检查失败：0.2.0 的安装包还没有准备好，过一会儿再试";
    QTest::newRow("只有另一个系统的安装包") << latestRelease("v0.2.0", {}, "uploaded", {kForeignPackageEnding})
                                            << "检查失败：0.2.0 的安装包还没有准备好，过一会儿再试";
}

void CaptureTest::failedCheckIsExplained()
{
    QFETCH(platform::HttpResponse, response);
    QFETCH(QString, problem);
    // 自动检查失败时不提示。
    FakeHttpRequest::answer(response);
    openUpdates();
    QCOMPARE(updateStatus(), "点“检查更新”，看看有没有新版本");
    QCOMPARE(updateProblem(), "");

    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(response);
    QCOMPARE(updateProblem(), problem);
    QVERIFY(!updateControl<QPushButton>("update"));
    QCOMPARE(clippedUpdateTexts(), QStringList());
    // 再试一次时，上次的问题收起。
    clickPushButton(m_settings.get(), "检查更新");
    QCOMPARE(updateProblem(), "");
    FakeHttpRequest::answer(latestRelease("v0.1.0"));
    QCOMPARE(updateStatus(), "已经是最新版本");
}

void CaptureTest::updatesAreCheckedDaily()
{
    turnOffAutomaticUpdates();
    // 启动时还没有连上网，之后接着试。
    FakeHttpRequest::answer({.error = "没有网络"});
    passHour();
    QVERIFY(FakeHttpRequest::current);
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QCOMPARE(m_updater->newVersion(), "0.2.0");
    // 检查过了，当天不再检查。
    passHour();
    QVERIFY(!FakeHttpRequest::current);

    // 用户正在检查时不打断他。
    m_updater = std::make_unique<update::Updater>();
    openUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    const FakeHttpRequest *request = FakeHttpRequest::current;
    passHour();
    QCOMPARE(FakeHttpRequest::current, request);
}

// 不用打开设置，也不用点按钮。
void CaptureTest::updatesAreInstalledAutomatically()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QCOMPARE(FakeHttpRequest::current->url, packageUrl("0.2.0"));
    openUpdates();
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QVERIFY(!updateControl<QPushButton>("update"));
    finishDownload();
    QCOMPARE(updateStatus(), "0.2.0 已经下载好");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    QCOMPARE(updateProblem(), "");
    m_settings->close();
    // 可能刚刚还在用，过几分钟再重新启动。
    QCOMPARE(FakeInstaller::current->installs, 0);
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 1);
    // 用户可能正在用别的程序，不弹出窗口。
    QVERIFY(!FakeInstaller::current->progressShown);
    QCOMPARE(restart.count(), 1);
}

// 重新启动会关掉用户正在用的窗口，所以要等到都不用了。
void CaptureTest::automaticInstallWaitsUntilUnused()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    PinnedImage *pin = pinSelection(plainFrame());
    m_session.reset();
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    finishDownload();
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);
    QTest::mouseDClick(pin, Qt::LeftButton, {}, pin->rect().center());

    openSettings();
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);
    m_settings->close();

    m_updater->setCapturing(true);
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);
    m_updater->setCapturing(false);
    QCOMPARE(FakeInstaller::current->installs, 0);
    QCOMPARE(restart.count(), 0);

    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 只自动下载时，什么时候安装由用户决定。
void CaptureTest::downloadedUpdateCanWaitForUser()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    openUpdates();
    clickUpdateOption("自动安装更新");
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    finishDownload();
    QCOMPARE(updateStatus(), "0.2.0 已经下载好");
    m_settings->close();
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);

    // 不用再下载一次，马上就能安装。
    openUpdates();
    clickPushButton(m_settings.get(), "更新并重新启动");
    QCOMPARE(FakeInstaller::current->installs, 1);
    QVERIFY(FakeInstaller::current->progressShown);
    QCOMPARE(restart.count(), 1);
}

// 没有下载就没有东西可以安装，所以自动安装跟着自动下载关掉。
void CaptureTest::automaticUpdatesCanBeTurnedOff()
{
    const auto options = [this] {
        const QCheckBox *download = settingsOption("自动下载更新");
        const QCheckBox *install = settingsOption("自动安装更新");
        return QList<bool>{download->isChecked(), install->isChecked(), install->isEnabled()};
    };
    openUpdates();
    QCOMPARE(options(), QList<bool>({true, true, true}));
    clickUpdateOption("自动下载更新");
    QCOMPARE(options(), QList<bool>({false, false, false}));
    openUpdates();
    QCOMPARE(options(), QList<bool>({false, false, false}));
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(clippedUpdateTexts(), QStringList());

    // 重新打开时，自动安装回到原来的选择，已经找到的新版本马上开始下载。
    clickUpdateOption("自动下载更新");
    QCOMPARE(options(), QList<bool>({true, true, true}));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    // 下载到一半关掉，不再继续。
    clickUpdateOption("自动下载更新");
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(updateStatus(), "有新版本 0.2.0");

    // 用户自己点的下载不受影响。
    clickPushButton(m_settings.get(), "更新并重新启动");
    clickUpdateOption("自动下载更新");
    clickUpdateOption("自动安装更新");
    clickUpdateOption("自动下载更新");
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    clickUpdateOption("自动下载更新");
    QCOMPARE(options(), QList<bool>({true, false, true}));
    openUpdates();
    QCOMPARE(options(), QList<bool>({true, false, true}));
}

void CaptureTest::failedAutomaticUpdateIsExplained()
{
    FakeInstaller::obstacle = "没有权限";
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    openUpdates();
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(updateProblem(), "没有权限");
    QVERIFY(updateControl<QPushButton>("update"));

    // 下载中断时，一小时后再试，不用等到第二天。
    FakeInstaller::obstacle.clear();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    FakeHttpRequest::answer({.error = "网络连接已中断。"});
    QCOMPARE(updateProblem(), "下载失败：网络连接已中断。");
    passHour();
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QCOMPARE(FakeHttpRequest::current->url, packageUrl("0.2.0"));
    QCOMPARE(updateProblem(), "");
}

// Windows 的安装包没有装好时会重新打开旧版本，不能一次又一次地自动安装和重新启动。
void CaptureTest::updateIsInstalledAutomaticallyOnce()
{
    m_session.reset();
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    finishDownload();
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 1);

    m_updater = std::make_unique<update::Updater>();
    FakeHttpRequest::answer(latestRelease("v0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    openUpdates();
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(updateProblem(), "已经安装过 0.2.0，但现在运行的还是旧版本，请再试一次");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    clickPushButton(m_settings.get(), "更新并重新启动");
    QCOMPARE(FakeHttpRequest::current->url, packageUrl("0.2.0"));

    // 更新的版本照常自动安装。
    m_updater = std::make_unique<update::Updater>();
    FakeHttpRequest::answer(latestRelease("v0.3.0"));
    QCOMPARE(FakeHttpRequest::current->url, packageUrl("0.3.0"));
}

void CaptureTest::updateCanBeInstalled()
{
    offerUpdate();
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    clickPushButton(m_settings.get(), "更新并重新启动");
    QCOMPARE(FakeHttpRequest::current->url, packageUrl("0.2.0"));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QVERIFY(!updateControl<QPushButton>("update"));
    QVERIFY(!updateControl<QPushButton>("check")->isEnabled());
    QCOMPARE(updateControl<QProgressBar>()->value(), 0);
    FakeHttpRequest::current->onProgress(90);
    QCOMPARE(updateControl<QProgressBar>()->value(), 45);
    // 关掉设置窗口，下载继续，再打开时还看得到进度。
    openUpdates();
    QCOMPARE(updateControl<QProgressBar>()->value(), 45);

    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    QCOMPARE(updateStatus(), "正在安装 0.2.0…");
    QVERIFY(!updateControl<QProgressBar>());
    QCOMPARE(FakeInstaller::current->package, kPackage);
    QCOMPARE(FakeInstaller::current->version, "0.2.0");
    QCOMPARE(restart.count(), 0);
    FakeInstaller::finish();
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

void CaptureTest::failedUpdateIsExplained_data()
{
    QTest::addColumn<QString>("obstacle");
    QTest::addColumn<platform::HttpResponse>("response");
    QTest::addColumn<QString>("prepareProblem");
    QTest::addColumn<QString>("installProblem");
    QTest::addColumn<QString>("problem");
    const platform::HttpResponse complete{.status = 200, .body = kPackage};
    QTest::newRow("不能替换程序") << "没有权限" << platform::HttpResponse() << "" << "" << "没有权限";
    QTest::newRow("下载中断") << "" << platform::HttpResponse{.error = "网络连接已中断。"} << "" << ""
                              << "下载失败：网络连接已中断。";
    QTest::newRow("安装包删掉了") << "" << platform::HttpResponse{.status = 404, .body = "Not Found"} << "" << ""
                                  << "下载失败：GitHub 返回错误 404，过一会儿再试";
    QTest::newRow("内容不对") << "" << platform::HttpResponse{.status = 200, .body = "别的内容"} << "" << ""
                              << "下载失败：收到的内容和发布的安装包不一样，请再试一次";
    QTest::newRow("签名不对") << "" << complete << "签名不一样" << "" << "安装失败：签名不一样";
    QTest::newRow("替换失败") << "" << complete << "" << "磁盘已满" << "安装失败：磁盘已满";
}

// 哪一步失败都说明原因，可以再试一次。
void CaptureTest::failedUpdateIsExplained()
{
    QFETCH(QString, obstacle);
    QFETCH(platform::HttpResponse, response);
    QFETCH(QString, prepareProblem);
    QFETCH(QString, installProblem);
    QFETCH(QString, problem);
    offerUpdate();
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    FakeInstaller::obstacle = obstacle;
    FakeInstaller::error = installProblem;
    clickPushButton(m_settings.get(), "更新并重新启动");
    // 不能替换程序时，不用等下载完就告诉用户。
    QCOMPARE(bool(FakeHttpRequest::current), obstacle.isEmpty());
    if (obstacle.isEmpty())
        FakeHttpRequest::answer(response);
    if (FakeInstaller::current)
        FakeInstaller::finish(prepareProblem);
    QCOMPARE(updateProblem(), problem);
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    QCOMPARE(restart.count(), 0);
    QVERIFY(!FakeInstaller::current);

    FakeInstaller::obstacle.clear();
    FakeInstaller::error.clear();
    clickPushButton(m_settings.get(), "更新并重新启动");
    QCOMPARE(updateProblem(), "");
    QCOMPARE(updateControl<QProgressBar>()->value(), 0);
    finishDownload();
    QCOMPARE(restart.count(), 1);
}

// 正在截图或录屏时可以下载，结束以后才替换程序和重新启动。
void CaptureTest::updateWaitsForCapture()
{
    offerUpdate();
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    clickPushButton(m_settings.get(), "更新并重新启动");
    m_updater->setCapturing(true);
    m_updater->setCapturing(false);
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    m_updater->setCapturing(true);
    FakeInstaller::finish();
    QCOMPARE(updateStatus(), "0.2.0 已经准备好，截图或录屏结束后自动更新");
    QCOMPARE(FakeInstaller::current->installs, 0);
    QCOMPARE(restart.count(), 0);
    m_updater->setCapturing(false);
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 更新说明很长时在里面滚动，窗口不跟着变高，也不用左右滚动。
void CaptureTest::longReleaseNotesCanBeScrolled()
{
    openUpdates();
    const QSize size = m_settings->size();
    FakeHttpRequest::answer(latestRelease("v0.2.0",
                                          QString("- 修复一个问题\n").repeated(200)
                                              + "- https://github.com/lainbo/stasis/" + QString(200, 'a')));
    openUpdates();
    QCOMPARE(m_settings->size(), size);
    const auto *notes = updateControl<QTextEdit>();
    QVERIFY(notes->verticalScrollBar()->maximum() > 0);
    QCOMPARE(notes->horizontalScrollBar()->maximum(), 0);
    QVERIFY(m_settings->rect().contains(QRect(notes->mapTo(m_settings.get(), QPoint()), notes->size())));
}

namespace {

// “--part 2/3” 只运行三份里的第二份，ctest 用它同时运行几份。其他参数交给 Qt Test。
QStringList testArguments()
{
    QStringList arguments = QCoreApplication::arguments();
    const qsizetype option = arguments.indexOf("--part");
    if (option < 0)
        return arguments;
    const QStringList part = arguments.takeAt(option + 1).split(u'/');
    arguments.removeAt(option);
    const QMetaObject &tests = CaptureTest::staticMetaObject;
    int index = 0;
    for (int i = tests.methodOffset(); i < tests.methodCount(); ++i) {
        const QByteArray name = tests.method(i).name();
        // 这些不是用例，由 Qt Test 在用例前后调用。
        if (name == "initTestCase" || name == "init" || name == "cleanup" || name.endsWith("_data"))
            continue;
        if (index++ % part[1].toInt() == part[0].toInt() - 1)
            arguments.append(name);
    }
    return arguments;
}

} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
    // 没有窗口的程序会被 Windows 11 当成后台程序降速，这里要求按正常速度运行。
    PROCESS_POWER_THROTTLING_STATE throttling{
        .Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION,
        .ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION,
        .StateMask = 0,
    };
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
#endif
    QApplication app(argc, argv);
    const FakeAppearance appearance;
    QCoreApplication::setOrganizationName("StasisE2E");
    QCoreApplication::setApplicationName("StasisE2E");
    CaptureTest test;
    return QTest::qExec(&test, testArguments());
}

#include "e2e.moc"
