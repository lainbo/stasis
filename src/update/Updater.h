#pragma once

#include <QDeadlineTimer>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>

namespace stasis::platform {
class HttpRequest;
struct HttpResponse;
class UpdateInstaller;
} // namespace stasis::platform

namespace stasis::update {

// 从 GitHub 的 Release 检查新版本，下载并替换现在的程序。创建后马上检查一次，之后每天一次。
class Updater : public QObject {
    Q_OBJECT

public:
    enum class Stage {
        // 还没有检查过，或者检查失败了。
        Unknown,
        UpToDate,
        // 有新版本，还没有开始更新，或者更新失败了。
        Available,
        Checking,
        Downloading,
        // 正在检查签名和替换程序。
        Installing,
        // 准备好了，等截图或录屏结束再替换程序。
        Waiting,
    };

    explicit Updater(QObject *parent = nullptr);
    ~Updater() override;

    Stage stage() const { return m_stage; }
    // 用户点的检查或更新为什么失败，没有失败时为空。自动检查失败时不说明。
    QString problem() const { return m_problem; }
    // 新版本的版本号，没有新版本时为空。
    QString newVersion() const { return m_release.version; }
    // 新版本的更新说明，Markdown 格式。
    QString releaseNotes() const { return m_release.notes; }
    // 已经下载了百分之几。
    int progress() const { return m_progress; }

    void check();
    // 下载并安装新版本，stage() 是 Available 时才能调用。完成后发出 restartRequested()。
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
    // 查询最新的版本，失败时调用 onProblem，参数是原因。
    void requestLatest(std::function<void(const QString &)> onProblem);
    void setProgress(int percent);
    // 下载好了，检查内容并准备安装。
    void prepare(const platform::HttpResponse &response);
    void install();

    Stage m_stage = Stage::Unknown;
    QString m_problem;
    Release m_release;
    int m_progress = 0;
    bool m_isCapturing = false;
    // 到这时才需要再自动检查。
    QDeadlineTimer m_nextCheck;
    // 正在进行的检查或下载，同一时间只有一个。
    std::unique_ptr<platform::HttpRequest> m_request;
    std::unique_ptr<platform::UpdateInstaller> m_installer;
};

} // namespace stasis::update
