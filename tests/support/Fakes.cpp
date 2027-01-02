#include "support/Fakes.h"

#include "platform/ContentDetection.h"
#include "platform/FileManager.h"
#include "platform/FontNames.h"
#include "platform/Glass.h"
#include "platform/GlobalHotkey.h"
#include "platform/ScreenRefresh.h"
#include "platform/TrayIcon.h"
#include "platform/Windowing.h"

#include <QColorSpace>
#include <QCursor>
#include <QDeadlineTimer>
#include <QHash>
#include <QScreen>
#include <QThread>

#include <private/qhighdpiscaling_p.h>

#include <mldsa_native.h>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <new>

#ifdef Q_OS_WIN
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// 要放在 windows.h 后面。
#include <psapi.h>
#else
#include <mach/mach.h>
#include <sys/resource.h>
#endif

// 整个测试程序都用它们申请和释放内存，包括被测试的代码。
void *operator new(std::size_t size)
{
    constexpr std::size_t large = 1 << 20;
    void *memory = memoryFull && size > large ? nullptr : std::malloc(size);
    if (!memory)
        throw std::bad_alloc();
    return memory;
}

void operator delete(void *memory) noexcept
{
    std::free(memory);
}

void operator delete(void *memory, std::size_t) noexcept
{
    std::free(memory);
}

void setMemoryFull(bool full)
{
    memoryFull = full;
    if (full)
        qputenv(kMemoryFull, "1");
    else
        qunsetenv(kMemoryFull);
}

QByteArray signedByAuthor(const QByteArray &content)
{
    // 种子全是 0，生成的私钥固定不变。
    static const QByteArray privateKey = [] {
        QByteArray key(MLDSA65_SECRETKEYBYTES, Qt::Uninitialized);
        QByteArray publicKey(MLDSA65_PUBLICKEYBYTES, Qt::Uninitialized);
        const uint8_t seed[MLDSA_SEEDBYTES]{};
        if (signing_keypair_internal(reinterpret_cast<uint8_t *>(publicKey.data()),
                                     reinterpret_cast<uint8_t *>(key.data()), seed)
            != 0)
            qFatal("不能生成测试用的私钥");
        return key;
    }();
    QByteArray signature(MLDSA65_BYTES, Qt::Uninitialized);
    // 纯签名模式，上下文为空。
    const uint8_t mode[2]{};
    const uint8_t random[MLDSA_RNDBYTES]{};
    if (signing_signature_internal(reinterpret_cast<uint8_t *>(signature.data()),
                                   reinterpret_cast<const uint8_t *>(content.constData()), size_t(content.size()), mode,
                                   sizeof(mode), random, reinterpret_cast<const uint8_t *>(privateKey.constData()), 0)
        != 0)
        qFatal("不能签名");
    return signature;
}

int usedMemory()
{
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS_EX info{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&info), sizeof(info));
    return int(info.PrivateUsage >> 20);
#else
    task_vm_info_data_t info{};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count);
    return int(info.phys_footprint >> 20);
#endif
}

int peakRecognitionMemory()
{
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS info{};
    GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof(info));
    return int(info.PeakPagefileUsage >> 20);
#else
    rusage usage{};
    getrusage(RUSAGE_CHILDREN, &usage);
    return int(usage.ru_maxrss >> 20);
#endif
}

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
    registeredHotkeys.remove(d->shortcut);
}

bool GlobalHotkey::setShortcut(const QKeySequence &shortcut)
{
    registeredHotkeys.remove(std::exchange(d->shortcut, {}));
    if (shortcut.isEmpty() || takenHotkeys.contains(shortcut) || registeredHotkeys.contains(shortcut))
        return false;
    d->shortcut = shortcut;
    registeredHotkeys.insert(shortcut, this);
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

int blendTitleBar(QWidget *)
{
    return 52;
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

void setWindowTop(QWidget *window, qreal top)
{
    const int y = qRound(top);
    if (window->y() != y)
        window->move(window->x(), y);
}

void prepareRecordingControl(QWidget *window)
{
    preparedWindows.insert(window);
}

void preparePinnedWindow(QWidget *window)
{
    preparedWindows.insert(window);
}

bool prepareGlassWindow(QWidget *window, int)
{
    if (glassSupported && glassInset > 0) {
        window->setContentsMargins(glassInset, glassInset, glassInset, glassInset);
        window->setGeometry(window->geometry().adjusted(-glassInset, -glassInset, glassInset, glassInset));
    }
    preparedWindows.insert(window);
    return glassSupported;
}

void releaseKeyboard(QWidget *)
{
    keyboardReleased = true;
}

void releaseMouse(QWidget *window)
{
    releasedWindows.insert(window);
}

void preparePopupWindow(QWidget *popup)
{
    preparedWindows.insert(popup);
}

void prepareShadowWindow(QWidget *shadow, QWidget *)
{
    preparedWindows.insert(shadow);
}

std::unique_ptr<DialogRaiser> raiseDialogs()
{
    struct Raiser : DialogRaiser {
        Raiser() { dialogsRaised = true; }
        ~Raiser() override { dialogsRaised = false; }
    };
    return std::make_unique<Raiser>();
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

QColorSpace screenColorSpace(QScreen *)
{
    return QColorSpace::DisplayP3;
}

QRect placeOnDesktop(const ScreenFrame &frame)
{
    return frame.geometry;
}

bool canJoin(const ScreenFrame &first, const ScreenFrame &second)
{
    return screensCanJoin || first.geometry == second.geometry;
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

// 离屏模式没有真实的屏幕，用定时器代替，每秒 60 次。
std::unique_ptr<ScreenRefreshWatcher> watchScreenRefresh(std::function<void(int)> onRefresh)
{
    struct Watcher : ScreenRefreshWatcher {
        ~Watcher() override
        {
            timer->stop();
            // 可能正在它的回调里。
            timer->deleteLater();
        }
        QTimer *timer = new QTimer;
    };
    auto watcher = std::make_unique<Watcher>();
    watcher->timer->setTimerType(Qt::PreciseTimer);
    QObject::connect(watcher->timer, &QTimer::timeout, qApp, [onRefresh = std::move(onRefresh)] { onRefresh(17); });
    watcher->timer->start(16);
    return watcher;
}

void showInFolder(const QString &path)
{
    shownInFolder.append(path);
    previousAppWasRestored = previousAppRestored;
}

std::unique_ptr<VideoPlayer> openVideo(const QString &path, QWidget *view, std::function<void(qint64)> onOpened)
{
    return std::make_unique<FakeVideo>(path, view, std::move(onOpened));
}

// 从左到右由红变蓝，看得出是第几张。
QList<QImage> videoThumbnails(const QString &, qint64, int count, const QSize &size,
                              const std::atomic<bool> &isCanceled)
{
    for (const QDeadlineTimer limit(10000); FakeVideo::thumbnailsAreSlow && !isCanceled && !limit.hasExpired();)
        QThread::msleep(1);
    QList<QImage> images;
    for (int i = 0; i < count; ++i) {
        // 比要的宽，和真实的一样要裁掉两边。
        images.append(QImage(size.width() * 2, size.height(), QImage::Format_RGB32));
        images.last().fill(QColor(255 - i * 18, 0, i * 18));
    }
    return images;
}

QList<float> soundLevels(const QString &, int, const std::atomic<bool> &)
{
    return FakeVideo::levels;
}

std::unique_ptr<VideoExport> exportVideo(const QString &path, const QString &target, const QList<TimeRange> &kept,
                                         std::function<void(int)> onProgress, std::function<void(const QString &)> done)
{
    return std::make_unique<FakeVideoExport>(path, target, kept, std::move(onProgress), std::move(done));
}

bool hasRoomToRecord(const QString &)
{
    return roomToRecord;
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

bool hasElementAccess()
{
    return false;
}

void requestElementAccess()
{
    accessSettingsOpened = true;
}

bool mustAddForElementAccess()
{
    return elementAccessNeedsAdding;
}

bool isSystemSettingsOpen()
{
    return systemSettingsOpen;
}

QRect systemSettingsArea()
{
    return systemSettingsPlace;
}

bool hasScreenCaptureAccess()
{
    return false;
}

void requestScreenCaptureAccess()
{
    accessSettingsOpened = true;
}

// 没有截屏权限，不会真的截屏。
void prepareScreenCapture()
{
    Q_UNREACHABLE();
}

void captureScreens(const QList<QScreen *> &, std::function<void(ScreenCaptureResult)>)
{
    Q_UNREACHABLE();
}

void setTrayIcon(QSystemTrayIcon *, const QString &, bool)
{
}

std::unique_ptr<ElementFinder> createElementFinder()
{
    return std::make_unique<FakeFinder>();
}

std::unique_ptr<HttpRequest> startHttpRequest(const HttpCall &call, std::function<void(const HttpResponse &)> done,
                                              std::function<void(QByteArrayView)> onData)
{
    return std::make_unique<FakeHttpRequest>(call, std::move(done), std::move(onData));
}

QString savedPassword(const QString &name)
{
    return FakePasswords::kept.value(name);
}

QString savePassword(const QString &name, const QString &password)
{
    if (FakePasswords::error.isEmpty())
        FakePasswords::kept[name] = password;
    return FakePasswords::error;
}

void removePassword(const QString &name)
{
    FakePasswords::kept.remove(name);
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

QString prepareUpdatePackagePath()
{
    removeUpdateFiles();
    QDir().mkpath(FakeInstaller::folder);
    return FakeInstaller::folder + "/安装包";
}

void removeUpdateFiles()
{
    QDir(FakeInstaller::folder).removeRecursively();
}

std::unique_ptr<UpdateInstaller> prepareUpdate(const QString &package, const QString &version, const QByteArray &sha256,
                                               std::function<void(const QString &)> done)
{
    return std::make_unique<FakeInstaller>(package, version, sha256, std::move(done));
}

#ifndef Q_OS_WIN
// 系统能认出的电话和地址。Windows 上用的是真正的实现。
static const QStringList kKnownContacts{"021-61234567", "上海市浦东新区世纪大道100号"};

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
