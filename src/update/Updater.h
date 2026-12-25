#pragma once

#include <QDeadlineTimer>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>

class QTimer;

namespace stasis::platform {
class HttpRequest;
struct HttpResponse;
class UpdateInstaller;
} // namespace stasis::platform

namespace stasis::update {

// 从 GitHub 的 Release 检查新版本，下载并替换现在的程序。创建后马上检查一次，之后每天一次。
// 找到以后要不要自动下载和安装由用户选择，保存在 QSettings 里。
class Updater : public QObject {
    Q_OBJECT

public:
    enum class Stage {
        // 还没有检查过，或者检查失败了。
        Unknown,
        UpToDate,
        // 有新版本，还没有开始下载，或者更新失败了。
        Available,
        Checking,
        Downloading,
        // 正在检查签名和替换程序。
        Installing,
        // 准备好了，等合适的时候再替换程序。
        Waiting,
    };

    explicit Updater(QObject *parent = nullptr);
    ~Updater() override;

    Stage stage() const { return m_stage; }
    // 检查或更新为什么失败，没有失败时为空。自动检查失败时不说明。
    QString problem() const { return m_problem; }
    // 新版本的版本号，没有新版本时为空。
    QString newVersion() const { return m_release.version; }
    // 新版本的更新说明，Markdown 格式。
    QString releaseNotes() const { return m_release.notes; }
    // 已经下载了百分之几。
    int progress() const { return m_progress; }

    // 找到新版本以后自动下载。
    bool downloadsAutomatically() const;
    void setDownloadsAutomatically(bool automatic);
    // 下载好以后，等用户不用 Stasis 时自动安装。不自动下载时也不自动安装，重新打开自动下载后回到原来的选择。
    bool installsAutomatically() const;
    void setInstallsAutomatically(bool automatic);

    void check();
    // 没有在检查或更新。下载好了还没有安装时也能检查，可能又发布了更新的。
    bool canCheck() const { return m_stage < Stage::Checking || canUpdate(); }
    // 有新版本，并且还没有调用过 update()。正在自动下载时要等它准备好。
    bool canUpdate() const { return m_stage == Stage::Available || (m_stage == Stage::Waiting && !m_isRequested); }
    // 再查一次，马上下载并安装最新的版本，canUpdate() 时才能调用。完成后发出 restartRequested()。
    void update();
    // 正在截图或录屏时不替换程序，也不重新启动，等它结束。
    void setCapturing(bool capturing);

signals:
    // progress() 以外的内容变了。
    void changed();
    void progressed(int percent);
    // 新版本已经装好，要重新启动 Stasis。
    void restartRequested();

private:
    struct Release {
        QString version;
        QString notes;
        QUrl package;
        qint64 packageSize = 0;
        // 安装包的校验值，形如 sha256:4fd0…。
        QString packageDigest;
    };

    void enter(Stage stage, const QString &problem = {});
    void fail(const QString &problem);
    void checkIfDue();
    // 查询最新的版本，和准备好的不一样时换成它。准备好的就是最新的时调用 onReady，失败时调用 onProblem，
    // 参数是给用户看的说明。
    void requestLatest(std::function<void()> onReady, std::function<void(const QString &)> onProblem);
    // m_release 是新版本，用户要求更新或者选了自动下载时开始下载。
    void offer();
    void download();
    void setProgress(int percent);
    // 下载好了，检查内容并准备安装。
    void prepare(const platform::HttpResponse &response);
    // 准备好了，现在合适就安装，否则过几分钟再看。
    void installWhenSuitable();
    // 准备好了，用户没有在用 Stasis，可以自动安装。
    bool canInstallAutomatically() const;
    void install();

    Stage m_stage = Stage::Unknown;
    QString m_problem;
    Release m_release;
    int m_progress = 0;
    // 用户要求马上更新，准备好以后不用等他不用 Stasis。
    bool m_isRequested = false;
    bool m_isCapturing = false;
    // 准备好以后，或者截图、录屏结束以后开始计时，到时间看一次用户是不是没有在用 Stasis。
    QTimer *m_idleTimer = nullptr;
    // 到这时才需要再自动检查。
    QDeadlineTimer m_nextCheck;
    // 正在进行的检查或下载，同一时间只有一个。
    std::unique_ptr<platform::HttpRequest> m_request;
    std::unique_ptr<platform::UpdateInstaller> m_installer;
};

} // namespace stasis::update
