#pragma once

// 测试用的平台实现和系统外观，只记录调用。

#include "platform/GlobalHotkey.h"
#include "platform/HttpRequest.h"
#include "platform/KeyPresses.h"
#include "platform/LoginItem.h"
#include "platform/OutsideClicks.h"
#include "platform/ScreenCapture.h"
#include "platform/ScreenRecording.h"
#include "platform/SystemSettings.h"
#include "platform/UpdateInstaller.h"
#include "platform/VideoEditing.h"
#include "platform/WindowDetection.h"

#include <QDesktopServices>
#include <QDir>
#include <QSet>
#include <QTest>
#include <QTimer>
#include <QUrl>

#include <private/qguiapplication_p.h>
#include <qpa/qplatformtheme.h>
#include <qpa/qwindowsysteminterface.h>

#include <atomic>
#include <functional>
#include <optional>
#include <utility>

using namespace stasis;

// 系统自带的字体。界面字体用来写屏幕上的文字，另外两种宋体用来检查中文名。
#ifdef Q_OS_WIN
inline const QString kInterfaceFont("Microsoft YaHei UI");
inline const QString kSongFont("SimSun");
inline const QString kSongName("宋体");
inline const QString kOtherSongFont("NSimSun");
inline const QString kOtherSongName("新宋体");
inline const QString kLatinFont("Georgia");
inline const QString kTwoWordFont("Lucida Console");
#else
inline const QString kInterfaceFont("PingFang SC");
inline const QString kSongFont("Songti SC");
inline const QString kSongName("宋体-简");
inline const QString kOtherSongFont("Songti TC");
inline const QString kOtherSongName("宋体-繁");
inline const QString kLatinFont("Helvetica");
inline const QString kTwoWordFont("Helvetica Neue");
#endif

// 准备好、还没显示的窗口。
inline QSet<const QWidget *> preparedWindows;
// 不再接收鼠标的窗口。
inline QSet<const QWidget *> releasedWindows;
// 弹出的对话框会不会显示在覆盖窗口上层。
inline bool dialogsRaised = false;
inline bool previousAppRestored = false;
inline bool keyboardReleased = false;
// 有没有让本程序成为前台程序。
inline bool appActivated = false;
// 有没有关闭其他程序弹出的菜单。
inline bool outsideMenusClosed = false;
// 关闭设置窗口以后，有没有回到用户上一个使用的程序。
inline bool frontLeft = false;
inline int cursorRefreshes = 0;
// 系统能不能在窗口底下垫玻璃。
inline bool glassSupported = true;
// 系统玻璃四周留出的透明边距。
inline int glassInset = 0;

// 代替系统的浅色和深色外观。离屏模式不分深浅，也不理会程序选的外观。
class FakeAppearance : public QPlatformTheme {
public:
    static inline FakeAppearance *current = nullptr;

    FakeAppearance()
        : m_original(std::exchange(QGuiApplicationPrivate::platform_theme, this))
    {
        // 用户选的强调色和高亮色，和程序自己的明显不同。macOS 上选中的文字和平时的颜色一样。
        for (QPalette *palette : {&m_light, &m_dark}) {
            for (const QPalette::ColorRole role : {QPalette::Accent, QPalette::Highlight})
                palette->setColor(role, QColor(255, 149, 0));
            palette->setColor(QPalette::HighlightedText, palette->color(QPalette::Text));
        }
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
        if (type != SystemPalette)
            return m_original->palette(type);
        return colorScheme() == Qt::ColorScheme::Dark ? &m_dark : &m_light;
    }
    const QFont *font(Font type) const override { return m_original->font(type); }
    QVariant themeHint(ThemeHint hint) const override { return m_original->themeHint(hint); }

private:
    QPlatformTheme *m_original = nullptr;
    // 没有设的颜色用默认的。
    QPalette m_light;
    QPalette m_dark{QColor(60, 60, 60), QColor(30, 30, 30)};
    Qt::ColorScheme m_system = Qt::ColorScheme::Light;
    // 程序选的，Unknown 是跟随系统。
    Qt::ColorScheme m_chosen = Qt::ColorScheme::Unknown;
};

// 每块屏幕的画面能不能接在一起。
inline bool screensCanJoin = true;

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

    void setPaused(bool paused) override { isPaused = paused; }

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
    bool isPaused = false;
};

// 依次在访达里打开文件夹并选中的文件。
inline QStringList shownInFolder;
// 打开文件夹时，用户原来的程序是不是已经回到前台。之后再回去会挡住文件夹。
inline bool previousAppWasRestored = false;

// 正在剪辑的视频。播放到了哪里由测试决定。
struct FakeVideo : platform::VideoPlayer {
    static inline FakeVideo *current = nullptr;
    // 之后打开的视频里的声音。
    static inline QList<float> levels;
    // 缩略图很久都读不完，要等到取消。
    static inline bool thumbnailsAreSlow = false;

    static void reset()
    {
        levels.clear();
        thumbnailsAreSlow = false;
    }

    FakeVideo(const QString &path, QWidget *view, std::function<void(qint64)> onOpened)
        : path(path)
        , view(view)
        , onOpened(std::move(onOpened))
    {
        current = this;
    }
    ~FakeVideo() override
    {
        if (current == this)
            current = nullptr;
    }

    void setPlaying(bool playing) override { isPlaying = playing; }
    void seek(qint64 time) override { now = time; }
    qint64 position() const override { return now; }

    // 打开好了，长度是 duration，为 0 时打不开。
    static void open(qint64 duration)
    {
        QVERIFY(current);
        const auto call = std::exchange(current->onOpened, nullptr);
        call(duration);
    }

    QString path;
    QWidget *view = nullptr;
    std::function<void(qint64)> onOpened;
    bool isPlaying = false;
    qint64 now = 0;
};

// 正在进行的导出。
struct FakeVideoExport : platform::VideoExport {
    static inline FakeVideoExport *current = nullptr;

    FakeVideoExport(const QString &path, const QString &target, const QList<platform::TimeRange> &kept,
                    std::function<void(int)> onProgress, std::function<void(const QString &)> done)
        : path(path)
        , target(target)
        , kept(kept)
        , onProgress(std::move(onProgress))
        , done(std::move(done))
    {
        current = this;
    }
    ~FakeVideoExport() override { current = nullptr; }

    // 写完了，或者因为 error 失败。
    static void finish(const QString &error = {})
    {
        QVERIFY(current);
        if (QFile file(current->target); error.isEmpty() && file.open(QFile::WriteOnly))
            file.write("trimmed");
        const auto call = current->done;
        call(error);
    }

    QString path;
    QString target;
    QList<platform::TimeRange> kept;
    std::function<void(int)> onProgress;
    std::function<void(const QString &)> done;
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

// 磁盘还有没有地方接着录。
inline bool roomToRecord = true;
// 有没有录屏时另外用到的权限，和用户会不会同意使用麦克风。
inline bool microphoneAllowed = false;
inline bool microphoneWillBeAllowed = false;
inline bool keyPressesAllowed = false;
// 有没有打开系统设置里的权限页面。
inline bool accessSettingsOpened = false;
// 系统设置现在开着没有，和它在最前面时占着屏幕上的哪里。
inline bool systemSettingsOpen = false;
inline QRect systemSettingsPlace;
// 允许识别界面元素时，要自己把 Stasis 加进列表，和 macOS 27.3 一样。
inline bool elementAccessNeedsAdding = false;

// 内存不足，申请不到大块的内存。用 setMemoryFull() 修改。
inline std::atomic<bool> memoryFull = false;
// 有这个环境变量时，用来识别文字的进程也内存不足。
inline constexpr const char *kMemoryFull = "STASIS_E2E_MEMORY_FULL";
void setMemoryFull(bool full);

// 测试程序现在占用的内存，和活动监视器、任务管理器里显示的一样，单位是 MB。
int usedMemory();

// 到现在为止，识别文字的进程最多占用过多少内存，单位是 MB。Windows 上就在测试程序里识别，还包括测试程序自己用的。
int peakRecognitionMemory();

struct FakePasswords {
    // 系统保管的密码。
    static inline QHash<QString, QString> kept;
    // 保存密码时为什么失败。
    static inline QString error;

    static void reset()
    {
        kept.clear();
        error.clear();
    }
};

// 开机时会不会自动启动。
inline platform::LoginItem loginItemState = platform::LoginItem::Off;
// 用户在系统设置里关掉了，程序自己打不开。
inline bool loginItemDenied = false;
// 打开或关闭自动启动时为什么失败。
inline QString loginItemError;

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

// 用测试的私钥签名，和发布时用 openssl 签的一样。公钥在 support/update-key.pub。
QByteArray signedByAuthor(const QByteArray &content);

// 正在进行的网络请求。收到的内容由测试决定。
struct FakeHttpRequest : platform::HttpRequest {
    static inline FakeHttpRequest *current = nullptr;
    // 和更新清单一起发布的签名，为空时是正确的签名。
    static inline std::optional<platform::HttpResponse> signature;

    FakeHttpRequest(const platform::HttpCall &call, std::function<void(const platform::HttpResponse &)> done,
                    std::function<void(QByteArrayView)> onData)
        : call(call)
        , done(std::move(done))
        , onData(std::move(onData))
    {
        current = this;
    }
    ~FakeHttpRequest() override
    {
        if (current == this)
            current = nullptr;
    }

    // 要保存到文件里的内容，已经收到了 content，还没有结束。
    static void receive(const QByteArray &content)
    {
        QVERIFY(current);
        const auto onPart = current->onData;
        const QByteArray part = content.sliced(std::exchange(current->received, content.size()));
        onPart(part);
    }

    // 结束这个请求。之后可能又开始了新的，current 是新的那个。收到更新清单以后接着要它的签名，一起回答。
    static void answer(const platform::HttpResponse &response)
    {
        QVERIFY(current);
        if (current->onData && !response.body.isEmpty()) {
            receive(response.body);
            // 保存不了时，请求已经取消。
            if (current)
                answer({.status = response.status});
            return;
        }
        const auto finish = std::exchange(current, nullptr)->done;
        finish(response);
        if (current
            && current->call.url == QUrl("https://github.com/lainbo/stasis/releases/latest/download/latest.json.sig"))
            answer(signature.value_or(platform::HttpResponse{.status = 200, .body = signedByAuthor(response.body)}));
    }

    platform::HttpCall call;
    std::function<void(const platform::HttpResponse &)> done;
    std::function<void(QByteArrayView)> onData;
    qsizetype received = 0;
};

// 正在进行的更新。
struct FakeInstaller : platform::UpdateInstaller {
    static inline FakeInstaller *current = nullptr;
    // 现在的程序为什么不能更新，替换程序时为什么失败。
    static inline QString obstacle;
    static inline QString error;
    // 放更新文件的文件夹。
    static inline QString folder;

    FakeInstaller(const QString &package, const QString &version, const QByteArray &sha256,
                  std::function<void(const QString &)> done)
        : package(package)
        , version(version)
        , sha256(sha256)
        , done(std::move(done))
    {
        // 临时文件放在同一个地方，上一次的要先清理完。
        QVERIFY(!current);
        current = this;
    }
    ~FakeInstaller() override
    {
        platform::removeUpdateFiles();
        current = nullptr;
    }

    QString install() override
    {
        ++installs;
        return error;
    }

    // 准备好了，或者因为 problem 失败。
    static void finish(const QString &problem = {})
    {
        QVERIFY(current);
        const auto call = current->done;
        call(problem);
    }

    // 下载好的安装包保存在哪里。
    QString package;
    QString version;
    QByteArray sha256;
    std::function<void(const QString &)> done;
    int installs = 0;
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
    // 打开上一个网址时，有没有先回到用户原来的程序。
    bool wasAppRestored = false;

public slots:
    void open(const QUrl &url)
    {
        opened.append(url);
        wasAppRestored = previousAppRestored;
    }
};

// 被其他程序占用、不能再注册的全局快捷键。
inline QList<QKeySequence> takenHotkeys;
// 本程序已经注册的全局快捷键。和 macOS 一样，同一个不能注册两次。
inline QHash<QKeySequence, platform::GlobalHotkey *> registeredHotkeys;
