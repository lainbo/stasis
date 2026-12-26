#include "support/Fakes.h"

#include "platform/ContentDetection.h"
#include "platform/FontNames.h"
#include "platform/GlobalHotkey.h"
#include "platform/ImageWriting.h"
#include "platform/Windowing.h"

#include <QColorSpace>
#include <QCursor>
#include <QHash>
#include <QScreen>

#include <private/qhighdpiscaling_p.h>

#include <cstdlib>
#include <memory>
#include <new>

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

void prepareRecordingControl(QWidget *window)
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
    return file.open(QFile::WriteOnly) && file.write("avif") > 0 && !diskFull;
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
