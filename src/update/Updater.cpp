#include "update/Updater.h"

#include "platform/HttpRequest.h"
#include "platform/UpdateInstaller.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QVersionNumber>

#include <algorithm>
#include <chrono>
#include <utility>

namespace stasis::update {

namespace {

using namespace std::chrono_literals;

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

// 没有得到内容的原因，得到时为空。
QString problemWith(const platform::HttpResponse &response)
{
    if (!response.error.isEmpty())
        return response.error;
    if (response.status != 200)
        return Updater::tr("GitHub 返回错误 %1，过一会儿再试").arg(response.status);
    return {};
}

} // namespace

Updater::Updater(QObject *parent)
    : QObject(parent)
{
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &Updater::checkIfDue);
    timer->start(kTimerInterval);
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
    enter(m_release.version.isEmpty() ? Stage::Unknown : Stage::Available, problem);
}

void Updater::check()
{
    enter(Stage::Checking);
    requestLatest([this](const QString &problem) { fail(tr("检查失败：%1").arg(problem)); });
}

void Updater::checkIfDue()
{
    // 用户正在检查或更新时不打断他。
    if (m_nextCheck.hasExpired() && m_stage < Stage::Checking)
        requestLatest([](const QString &) { });
}

void Updater::requestLatest(std::function<void(const QString &)> onProblem)
{
    m_request = platform::startHttpRequest(
        QUrl(kLatestRelease), [this, onProblem = std::move(onProblem)](const platform::HttpResponse &response) {
            // 还没有发布过任何版本时，状态码是 404，回答里没有版本号。
            if (const QString problem = problemWith(response); response.status != 404 && !problem.isEmpty()) {
                onProblem(problem);
                return;
            }
            m_nextCheck.setRemainingTime(kCheckInterval);
            const QJsonObject json = QJsonDocument::fromJson(response.body).object();
            // 标签是 v 加上版本号。
            const QString version = json["tag_name"].toString().mid(1);
            if (QVersionNumber::fromString(version)
                <= QVersionNumber::fromString(QCoreApplication::applicationVersion())) {
                m_release = {};
                enter(Stage::UpToDate);
                return;
            }
            const QJsonArray assets = json["assets"].toArray();
            const auto found = std::ranges::find_if(assets, [&](const QJsonValue &asset) {
                return asset["name"] == "Stasis-" + version + kPackageEnding && asset["state"] == "uploaded";
            });
            if (found == assets.end()) {
                onProblem(tr("%1 的安装包还没有准备好，过一会儿再试").arg(version));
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
            enter(Stage::Available);
        });
}

void Updater::update()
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
    if (problem.isEmpty()
        && m_release.packageDigest
            != "sha256:" + QCryptographicHash::hash(response.body, QCryptographicHash::Sha256).toHex())
        problem = tr("收到的内容和发布的安装包不一样，请再试一次");
    if (!problem.isEmpty()) {
        fail(tr("下载失败：%1").arg(problem));
        return;
    }
    enter(Stage::Installing);
    m_installer = platform::prepareUpdate(response.body, m_release.version, [this](const QString &reason) {
        if (!reason.isEmpty())
            fail(tr("安装失败：%1").arg(reason));
        else if (m_isCapturing)
            enter(Stage::Waiting);
        else
            install();
    });
}

void Updater::setCapturing(bool capturing)
{
    m_isCapturing = capturing;
    if (!capturing && m_stage == Stage::Waiting)
        install();
}

void Updater::install()
{
    enter(Stage::Installing);
    if (const QString reason = m_installer->install(); reason.isEmpty())
        emit restartRequested();
    else
        fail(tr("安装失败：%1").arg(reason));
}

} // namespace stasis::update
