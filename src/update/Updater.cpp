#include "update/Updater.h"

#include "platform/HttpRequest.h"
#include "platform/UpdateInstaller.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QJsonArray>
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

// 最新的正式版本，不包括草稿和预发布的。不登录时，同一个网络每小时最多查 60 次。
constexpr auto kLatestRelease = "https://api.github.com/repos/lainbo/stasis/releases/latest";
// 安装包的文件名在版本号后面的部分，和 scripts/package.sh、scripts/package.ps1 生成的一样。
#ifdef Q_OS_WIN
constexpr auto kPackageEnding = "-Setup.exe";
#else
constexpr auto kPackageEnding = ".dmg";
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
        return Updater::tr("GitHub 返回错误 %1，过一会儿再试").arg(response.status);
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

Updater::~Updater() = default;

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
        m_request.reset();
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

void Updater::requestLatest(std::function<void()> onReady, std::function<void(const QString &)> onProblem)
{
    m_request = platform::startHttpRequest(
        QUrl(kLatestRelease),
        [this, onReady = std::move(onReady), onProblem = std::move(onProblem)](const platform::HttpResponse &response) {
            const auto explain = [](const QString &problem) { return tr("检查失败：%1").arg(problem); };
            // 还没有发布过任何版本时，状态码是 404，回答里没有版本号。
            if (const QString problem = problemWith(response); response.status != 404 && !problem.isEmpty()) {
                onProblem(explain(problem));
                return;
            }
            m_nextCheck.setRemainingTime(kCheckInterval);
            const QJsonObject json = QJsonDocument::fromJson(response.body).object();
            // 标签是 v 加上版本号。
            const QString version = json["tag_name"].toString().mid(1);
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
            const QJsonArray assets = json["assets"].toArray();
            const auto found = std::ranges::find_if(assets, [&](const QJsonValue &asset) {
                return asset["name"] == "Stasis-" + version + kPackageEnding && asset["state"] == "uploaded";
            });
            if (found == assets.end()) {
                enter(Stage::Unknown);
                onProblem(explain(tr("%1 的安装包还没有准备好，过一会儿再试").arg(version)));
                return;
            }
            const QJsonObject package = found->toObject();
            m_release = {
                .version = version,
                .notes = json["body"].toString(),
                .package = QUrl(package["browser_download_url"].toString()),
                .packageSize = package["size"].toInteger(),
                .packageDigest = package["digest"].toString(),
            };
            offer();
        });
}

void Updater::offer()
{
    if (m_isRequested) {
        download();
        return;
    }
    // Windows 的安装包没有装好时会重新打开旧版本，再自动安装会一次又一次地重新启动。
    if (QSettings().value(kInstalledKey).toString() == m_release.version) {
        fail(tr("已经安装过 %1，但现在运行的还是旧版本，请再试一次").arg(m_release.version));
        return;
    }
    enter(Stage::Available);
    if (downloadsAutomatically())
        download();
}

void Updater::update()
{
    m_isRequested = true;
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
    m_request = platform::startHttpRequest(
        m_release.package, [this](const platform::HttpResponse &response) { prepare(response); },
        [this](qint64 received) { setProgress(int(received * 100 / m_release.packageSize)); });
}

void Updater::setProgress(int percent)
{
    m_progress = percent;
    emit progressed(percent);
}

void Updater::prepare(const platform::HttpResponse &response)
{
    QString problem = problemWith(response);
    // 安装包和校验值都来自 GitHub，所以只能发现下载出错。Windows 的安装包没有签名，有人用作者的账号换掉它时发现不了。
    if (problem.isEmpty()
        && m_release.packageDigest
            != "sha256:" + QCryptographicHash::hash(response.body, QCryptographicHash::Sha256).toHex())
        problem = tr("收到的内容和发布的安装包不一样，请再试一次");
    if (!problem.isEmpty()) {
        // 网络断了和检查失败时一样，一小时后再试。
        if (!response.error.isEmpty())
            m_nextCheck = {};
        fail(tr("下载失败：%1").arg(problem));
        return;
    }
    enter(Stage::Installing);
    m_installer = platform::prepareUpdate(response.body, m_release.version, [this](const QString &reason) {
        if (reason.isEmpty())
            installWhenSuitable();
        else
            fail(tr("安装失败：%1").arg(reason));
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
        fail(tr("安装失败：%1").arg(reason));
        return;
    }
    QSettings().setValue(kInstalledKey, m_release.version);
    emit restartRequested();
}

} // namespace stasis::update
