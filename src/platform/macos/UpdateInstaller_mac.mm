#include "platform/UpdateInstaller.h"

#include "platform/Translation.h"

#include <QByteArray>
#include <QOperatingSystemVersion>
#include <QVersionNumber>

#import <Foundation/Foundation.h>
#import <Security/Security.h>

#include <cerrno>
#include <cstdio>
#include <utility>

namespace stasis::platform {

namespace {

// 临时文件都放在这里。要和现在的程序在同一个卷上，才能直接互换。
NSURL *updateFolder()
{
    return [NSBundle.mainBundle.bundleURL.URLByDeletingLastPathComponent URLByAppendingPathComponent:@".Stasis-update"];
}

bool runHdiutil(NSArray<NSString *> *arguments)
{
    NSTask *task = [[NSTask alloc] init];
    task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/hdiutil"];
    task.arguments = arguments;
    task.standardOutput = NSFileHandle.fileHandleWithNullDevice;
    task.standardError = NSFileHandle.fileHandleWithNullDevice;
    if (![task launchAndReturnError:nil])
        return false;
    [task waitUntilExit];
    return task.terminationStatus == 0;
}

// app 的签名完整，并且系统会把它和正在运行的程序当成同一个。这时已经授予的权限在更新后仍然有效，
// 被别人换过的程序也通不过。
bool isSignedLikeRunningApp(NSURL *app)
{
    SecCodeRef running = nullptr;
    if (SecCodeCopySelf(kSecCSDefaultFlags, &running) != errSecSuccess)
        return false;
    const id runningCode = CFBridgingRelease(running);
    SecRequirementRef copiedRequirement = nullptr;
    if (SecCodeCopyDesignatedRequirement((__bridge SecStaticCodeRef)runningCode, kSecCSDefaultFlags, &copiedRequirement)
        != errSecSuccess)
        return false;
    const id requirement = CFBridgingRelease(copiedRequirement);
    SecStaticCodeRef created = nullptr;
    if (SecStaticCodeCreateWithPath((__bridge CFURLRef)app, kSecCSDefaultFlags, &created) != errSecSuccess)
        return false;
    const id code = CFBridgingRelease(created);
    const SecCSFlags flags = kSecCSCheckNestedCode | kSecCSCheckAllArchitectures | kSecCSStrictValidate;
    return SecStaticCodeCheckValidity((__bridge SecStaticCodeRef)code, flags, (__bridge SecRequirementRef)requirement)
        == errSecSuccess;
}

// 版本号应当是 version 的 app 为什么不能安装，可以安装时为空。
QString problemWithApp(NSURL *app, const QString &version)
{
    if (!isSignedLikeRunningApp(app))
        return tr("update.wrongSignature");
    // NSBundle 会记住同一个路径上以前的内容，所以直接读文件。
    NSDictionary *info =
        [NSDictionary dictionaryWithContentsOfURL:[app URLByAppendingPathComponent:@"Contents/Info.plist"] error:nil];
    if (![info[@"CFBundleIdentifier"] isEqual:NSBundle.mainBundle.bundleIdentifier]
        || ![info[@"CFBundleShortVersionString"] isEqual:version.toNSString()])
        return tr("update.wrongApp").arg(version);
    const QString system = QString::fromNSString(info[@"LSMinimumSystemVersion"]);
    if (QVersionNumber::fromString(system) > QOperatingSystemVersion::current().version())
        return tr("update.oldSystem").arg(system);
    return {};
}

class AppInstaller : public UpdateInstaller {
public:
    AppInstaller(const QString &package, const QString &version, std::function<void(const QString &)> done)
    {
        const std::weak_ptr<void> alive = m_alive;
        NSString *image = package.toNSString();
        // block 不会复制引用指向的对象，要先复制到局部变量。
        const QString wanted = version;
        dispatch_async(m_queue, ^{
            const QString problem = prepare(image, wanted);
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!alive.expired())
                    done(problem);
            });
        });
    }

    ~AppInstaller() override
    {
        // 正在挂载或复制时等它结束，否则会留下挂载的安装包。
        dispatch_sync(m_queue, ^{});
        removeUpdateFiles();
    }

    QString install() override
    {
        if (renamex_np(m_newApp.fileSystemRepresentation, m_app.fileSystemRepresentation, RENAME_SWAP) == 0)
            return {};
        NSError *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
        return QString::fromNSString(error.localizedDescription);
    }

private:
    // 把 image 里的程序取出来，放在 m_newApp。返回失败的原因，成功时为空。
    QString prepare(NSString *image, const QString &version) const
    {
        NSFileManager *files = NSFileManager.defaultManager;
        NSURL *volume = [updateFolder() URLByAppendingPathComponent:@"volume"];
        NSError *error = nil;
        if (![files createDirectoryAtURL:volume withIntermediateDirectories:YES attributes:nil error:&error])
            return QString::fromNSString(error.localizedDescription);
        if (!runHdiutil(@[ @"attach", image, @"-mountpoint", volume.path, @"-readonly", @"-nobrowse", @"-noautoopen" ]))
            return tr("update.cannotOpen");
        const BOOL copied = [files copyItemAtURL:[volume URLByAppendingPathComponent:@"Stasis.app"]
                                           toURL:m_newApp
                                           error:&error];
        runHdiutil(@[ @"detach", volume.path, @"-force" ]);
        // 检查复制出来的这一份，它就是之后要运行的。
        return copied ? problemWithApp(m_newApp, version) : QString::fromNSString(error.localizedDescription);
    }

    NSURL *m_app = NSBundle.mainBundle.bundleURL;
    // 新版本。替换以后，这里是原来的程序。
    NSURL *m_newApp = [updateFolder() URLByAppendingPathComponent:@"Stasis.app"];
    dispatch_queue_t m_queue = dispatch_queue_create(
        "com.stasis.update",
        dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, 0));
    // 销毁以后不再调用回调。
    std::shared_ptr<void> m_alive = std::make_shared<bool>();
};

} // namespace

QString problemWithUpdating()
{
    NSURL *app = NSBundle.mainBundle.bundleURL;
    NSNumber *isReadOnly = nil;
    [app getResourceValue:&isReadOnly forKey:NSURLVolumeIsReadOnlyKey error:nil];
    // 从安装包里直接打开，或者下载以后没有移动过就打开时，macOS 从只读的卷上运行它。
    if (isReadOnly.boolValue)
        return tr("update.notInstalled.macos");
    NSString *folder = app.URLByDeletingLastPathComponent.path;
    NSFileManager *files = NSFileManager.defaultManager;
    if (![files isWritableFileAtPath:folder] || ![files isWritableFileAtPath:app.path])
        return tr("update.noPermission").arg(QString::fromNSString([files displayNameAtPath:folder]));
    return {};
}

QString prepareUpdatePackagePath()
{
    // 上次更新到一半被强制退出时会留下。
    removeUpdateFiles();
    [NSFileManager.defaultManager createDirectoryAtURL:updateFolder()
                           withIntermediateDirectories:YES
                                            attributes:nil
                                                 error:nil];
    return QString::fromNSString([updateFolder() URLByAppendingPathComponent:@"Stasis.dmg"].path);
}

void removeUpdateFiles()
{
    [NSFileManager.defaultManager removeItemAtURL:updateFolder() error:nil];
}

std::unique_ptr<UpdateInstaller> prepareUpdate(const QString &package, const QString &version, const QByteArray &,
                                               std::function<void(const QString &)> done)
{
    return std::make_unique<AppInstaller>(package, version, std::move(done));
}

} // namespace stasis::platform
