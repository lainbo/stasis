#include "update/Updater.h"

#include "platform/HttpRequest.h"
#include "platform/UpdateInstaller.h"
#include "update/Signature.h"

#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>
#include <QVersionNumber>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <utility>

namespace stasis::update {

namespace {

using namespace std::chrono_literals;

// 最新正式版的更新清单，由 scripts/release_manifest.py 生成，和安装包一起上传。
// 不用 api.github.com：不登录时，同一个网络每小时最多查 60 次。
constexpr auto kLatestRelease = "https://github.com/lainbo/stasis/releases/latest/download/latest.json";
// 清单里对应当前系统的安装包键名，和 scripts/release_manifest.py 生成的一样。
#ifdef Q_OS_WIN
constexpr auto kPlatform = "windows";
#else
constexpr auto kPlatform = "macos";
#endif
constexpr auto kCheckInterval = 24h;
// 每隔这么久看一次有没有到时间。检查失败时不用等一天，电脑睡眠以后也不会错过。
constexpr auto kTimerInterval = 1h;
// 这么久没有截图，才算没有在用 Stasis。
constexpr auto kIdleTime = 5min;

constexpr auto kDownloadsKey = "update/downloadsAutomatically";
constexpr auto kInstallsKey = "update/installsAutomatically";
// 最近一次安装的版本。
constexpr auto kInstalledKey = "update/installedVersion";

// 没有得到内容的原因，得到时为空。
QString problemWith(const platform::HttpResponse &response)
{
    if (!response.error.isEmpty())
        return response.error;
    if (response.status != 200)
        return Updater::tr("update.serverError").arg(response.status);
    return {};
}

// 开着设置、固定在屏幕上的图片或者提示框。
bool hasOpenWindow()
{
    return std::ranges::any_of(QApplication::topLevelWidgets(), &QWidget::isVisible);
}

} // namespace

Updater::Updater(QObject *parent)
    : QObject(parent)
    , m_idleTimer(new QTimer(this))
{
    auto *checkTimer = new QTimer(this);
    checkTimer->setObjectName("check");
    connect(checkTimer, &QTimer::timeout, this, &Updater::checkIfDue);
    checkTimer->start(kTimerInterval);
    m_idleTimer->setObjectName("idle");
    m_idleTimer->setInterval(kIdleTime);
    connect(m_idleTimer, &QTimer::timeout, this, [this] {
        if (!canInstallAutomatically())
            return;
        // 可能等了很久，又发布了更新的。查不到时过几分钟再试。
        requestLatest(
            [this] {
                if (canInstallAutomatically())
                    install();
            },
            [](const QString &) {});
    });
    checkIfDue();
}

Updater::~Updater()
{
    if (m_stage == Stage::Downloading)
        stopDownload();
}

void Updater::enter(Stage stage, const QString &problem)
{
    m_stage = stage;
    m_problem = problem;
    emit changed();
}

void Updater::fail(const QString &problem)
{
    m_installer.reset();
    m_isRequested = false;
    enter(m_release.version.isEmpty() ? Stage::Unknown : Stage::Available, problem);
}

bool Updater::downloadsAutomatically() const
{
    return QSettings().value(kDownloadsKey, true).toBool();
}

void Updater::setDownloadsAutomatically(bool automatic)
{
    QSettings().setValue(kDownloadsKey, automatic);
    if (automatic && m_stage == Stage::Available) {
        offer();
    } else if (!automatic && m_stage == Stage::Downloading && !m_isRequested) {
        stopDownload();
        enter(Stage::Available);
    } else {
        emit changed();
    }
}

bool Updater::installsAutomatically() const
{
    return downloadsAutomatically() && QSettings().value(kInstallsKey, true).toBool();
}

void Updater::setInstallsAutomatically(bool automatic)
{
    QSettings().setValue(kInstallsKey, automatic);
    emit changed();
}

void Updater::check()
{
    enter(Stage::Checking);
    requestLatest([this] { installWhenSuitable(); },
                  [this](const QString &problem) {
                      // 之前下载好的还能安装。
                      if (m_installer)
                          enter(Stage::Waiting, problem);
                      else
                          fail(problem);
                  });
}

void Updater::checkIfDue()
{
    // 用户正在检查或更新时不打断他。
    if (m_nextCheck.hasExpired() && canCheck())
        requestLatest([this] { installWhenSuitable(); }, [](const QString &) {});
}

void Updater::requestManifest(std::function<void(const QByteArray &)> onManifest,
                              std::function<void(const QString &)> onProblem)
{
    m_request = platform::startHttpRequest(
        QUrl(kLatestRelease),
        [this, onManifest = std::move(onManifest),
         onProblem = std::move(onProblem)](const platform::HttpResponse &response) {
            if (const QString problem = problemWith(response); !problem.isEmpty()) {
                onProblem(problem);
                return;
            }
            // 清单和安装包放在一起，能换掉安装包的人也能换掉清单里的校验值，所以先确认清单是作者发布的。
            m_request = platform::startHttpRequest(
                QUrl(kLatestRelease + QStringLiteral(".sig")),
                [onManifest, onProblem, manifest = response.body](const platform::HttpResponse &signature) {
                    QString problem = problemWith(signature);
                    if (problem.isEmpty() && !isSignedByAuthor(manifest, signature.body))
                        problem = tr("update.wrongManifest");
                    if (problem.isEmpty())
                        onManifest(manifest);
                    else
                        onProblem(problem);
                });
        });
}

void Updater::requestLatest(std::function<void()> onReady, std::function<void(const QString &)> onProblem)
{
    const auto explain = [onProblem = std::move(onProblem)](const QString &problem) {
        onProblem(tr("update.checkFailed").arg(problem));
    };
    requestManifest(
        [this, onReady = std::move(onReady), explain](const QByteArray &manifest) {
            m_nextCheck.setRemainingTime(kCheckInterval);
            const QJsonObject json = QJsonDocument::fromJson(manifest).object();
            const QString version = json["version"].toString();
            if (m_installer && version == m_release.version) {
                onReady();
                return;
            }
            // 之前找到的已经不是最新的，不再安装。
            m_installer.reset();
            m_release = {};
            if (QVersionNumber::fromString(version)
                <= QVersionNumber::fromString(QCoreApplication::applicationVersion())) {
                m_isRequested = false;
                enter(Stage::UpToDate);
                return;
            }
            const QJsonObject package = json["packages"].toObject()[kPlatform].toObject();
            const Release release{
                .version = version,
                .notes = json["notes"].toString(),
                .package = QUrl(package["url"].toString()),
                .packageSize = package["size"].toInteger(),
                .packageSha256 = QByteArray::fromHex(package["sha256"].toString().toLatin1()),
            };
            // 没有这个系统的安装包，或者缺少下载和检查要用的信息。
            if (!release.package.isValid() || release.packageSize <= 0
                || release.packageSha256.size() != QCryptographicHash::hashLength(QCryptographicHash::Sha256)) {
                enter(Stage::Unknown);
                explain(tr("update.packageMissing").arg(version));
                return;
            }
            m_release = release;
            offer();
        },
        explain);
}

void Updater::offer()
{
    if (m_isRequested) {
        download();
        return;
    }
    // Windows 的安装包没有装好时会重新打开旧版本，再自动安装会一次又一次地重新启动。
    if (QSettings().value(kInstalledKey).toString() == m_release.version) {
        fail(tr("update.stillOld").arg(m_release.version));
        return;
    }
    enter(Stage::Available);
    if (downloadsAutomatically())
        download();
}

void Updater::update()
{
    m_isRequested = true;
    if (m_stage == Stage::Downloading || m_stage == Stage::Installing) {
        emit changed();
        return;
    }
    enter(Stage::Checking);
    requestLatest([this] { installWhenSuitable(); },
                  [this](const QString &problem) {
                      // 不知道有没有更新的，仍然安装已经找到的。
                      if (m_installer)
                          installWhenSuitable();
                      else if (!m_release.version.isEmpty())
                          download();
                      else
                          fail(problem);
                  });
}

void Updater::download()
{
    if (const QString problem = platform::problemWithUpdating(); !problem.isEmpty()) {
        fail(problem);
        return;
    }
    setProgress(0);
    enter(Stage::Downloading);
    m_package.setFileName(platform::prepareUpdatePackagePath());
    m_packageHash.reset();
    // 不经过 QFile 的缓存，磁盘满了马上就知道。
    const bool isOpen = m_package.open(QIODevice::WriteOnly | QIODevice::Unbuffered);
    m_request = platform::startHttpRequest(
        m_release.package, [this](const platform::HttpResponse &response) { prepare(response); },
        [this, isOpen](QByteArrayView data) {
            if (!isOpen || m_package.write(data.data(), data.size()) != data.size()) {
                failDownload(m_package.errorString());
                return;
            }
            m_packageHash.addData(data);
            setProgress(int(m_package.pos() * 100 / m_release.packageSize));
        });
}

void Updater::stopDownload()
{
    m_request.reset();
    m_package.close();
    platform::removeUpdateFiles();
}

void Updater::failDownload(const QString &reason)
{
    stopDownload();
    fail(tr("update.downloadFailed").arg(reason));
}

void Updater::setProgress(int percent)
{
    m_progress = percent;
    emit progressed(percent);
}

void Updater::prepare(const platform::HttpResponse &response)
{
    QString problem = problemWith(response);
    if (problem.isEmpty() && m_packageHash.result() != m_release.packageSha256)
        problem = tr("update.wrongContent");
    if (!problem.isEmpty()) {
        // 网络断了和检查失败时一样，一小时后再试。
        if (!response.error.isEmpty())
            m_nextCheck = {};
        failDownload(problem);
        return;
    }
    m_package.close();
    enter(Stage::Installing);
    m_installer = platform::prepareUpdate(m_package.fileName(), m_release.version, m_release.packageSha256,
                                          [this](const QString &reason) {
                                              if (reason.isEmpty())
                                                  installWhenSuitable();
                                              else
                                                  fail(tr("update.installFailed").arg(reason));
                                          });
}

void Updater::installWhenSuitable()
{
    enter(Stage::Waiting);
    if (m_isRequested && !m_isCapturing)
        install();
    else
        m_idleTimer->start();
}

bool Updater::canInstallAutomatically() const
{
    return m_stage == Stage::Waiting && installsAutomatically() && !m_isCapturing && !hasOpenWindow();
}

void Updater::setCapturing(bool capturing)
{
    m_isCapturing = capturing;
    if (m_stage != Stage::Waiting)
        return;
    // 录屏可能很久，这期间可能又发布了更新的。
    if (m_isRequested && !capturing)
        update();
    else
        installWhenSuitable();
}

void Updater::install()
{
    m_idleTimer->stop();
    enter(Stage::Installing);
    if (const QString reason = m_installer->install(); !reason.isEmpty()) {
        fail(tr("update.installFailed").arg(reason));
        return;
    }
    QSettings().setValue(kInstalledKey, m_release.version);
    emit restartRequested();
}

} // namespace stasis::update
