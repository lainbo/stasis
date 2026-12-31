#include "support/Fixture.h"
#include "support/Releases.h"

#include <QLabel>
#include <QPushButton>

// 更新时只相信作者发布的内容。
class UpdateSafetyTest : public Fixture {
    Q_OBJECT

private slots:
    void unsignedReleaseIsRejected_data();
    void unsignedReleaseIsRejected();
    void incompleteReleaseIsRejected_data();
    void incompleteReleaseIsRejected();
    void packageIsSavedWhileDownloading();
    void unusedPackageIsRemoved_data();
    void unusedPackageIsRemoved();
    void failedSavingIsExplained();

private:
    void checkNow() const { clickPushButton(m_settings.get(), "检查更新"); }
    // “更新”里写着的问题，没有时为空。
    QString problem() const;
    // 找到了新版本，可以更新。
    bool isUpdateOffered() const;
};

QString UpdateSafetyTest::problem() const
{
    // 别的页面也有同名的，只看显示着的。
    for (const auto *label : m_settings->findChildren<QLabel *>("problem")) {
        if (label->isVisible())
            return label->text();
    }
    return {};
}

bool UpdateSafetyTest::isUpdateOffered() const
{
    return m_settings->findChild<QPushButton *>("update")->isVisible();
}

void UpdateSafetyTest::unsignedReleaseIsRejected_data()
{
    QTest::addColumn<platform::HttpResponse>("signature");
    QTest::addColumn<QString>("explanation");
    const auto signedAs = [](const QByteArray &signature) {
        return platform::HttpResponse{.status = 200, .body = signature};
    };
    QTest::newRow("没有签名") << platform::HttpResponse{.status = 404, .body = "Not Found"}
                              << "检查失败：GitHub 返回错误 404，过一会儿再试";
    QTest::newRow("签名没有下载完") << platform::HttpResponse{.error = "网络连接已中断。"}
                                    << "检查失败：网络连接已中断。";
    const QString wrong = "检查失败：更新信息的签名不对，可能被改动过";
    const QByteArray right = signedByAuthor(latestRelease("0.2.0").body);
    QTest::newRow("签名是空的") << signedAs({}) << wrong;
    QTest::newRow("签名少了一截") << signedAs(right.chopped(1)) << wrong;
    QByteArray changed = right;
    changed[0] = char(changed[0] ^ 1);
    QTest::newRow("签名不对") << signedAs(changed) << wrong;
    // 签完以后有人换了清单里的内容，签名还是原来的。
    QTest::newRow("清单被改过") << signedAs(signedByAuthor(latestRelease("0.2.0", "原来的说明").body)) << wrong;
}

// 能换掉 GitHub 上文件的人没有作者的私钥，他发布的版本不会提示，也不会下载。
void UpdateSafetyTest::unsignedReleaseIsRejected()
{
    QFETCH(platform::HttpResponse, signature);
    QFETCH(QString, explanation);
    FakeHttpRequest::signature = signature;
    // 自动检查时不提示，当天还会再试。
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    openSettingsPage("更新");
    QCOMPARE(problem(), "");
    QVERIFY(!isUpdateOffered());
    QMetaObject::invokeMethod(m_updater->findChild<QTimer *>("check"), "timeout");
    QVERIFY(FakeHttpRequest::current);

    checkNow();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(problem(), explanation);
    QVERIFY(!isUpdateOffered());
    // 菜单栏里的菜单也不显示。
    QCOMPARE(m_updater->newVersion(), "");

    // 重新发布了签名正确的，照常提示和下载。
    FakeHttpRequest::signature.reset();
    checkNow();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(problem(), "");
    QVERIFY(isUpdateOffered());
    QCOMPARE(m_updater->newVersion(), "0.2.0");
    QVERIFY(FakeHttpRequest::current);
}

void UpdateSafetyTest::incompleteReleaseIsRejected_data()
{
    QTest::addColumn<QString>("key");
    QTest::addColumn<QJsonValue>("value");
    const QJsonValue missing(QJsonValue::Undefined);
    QTest::newRow("没有地址") << "url" << missing;
    QTest::newRow("没有大小") << "size" << missing;
    QTest::newRow("大小是 0") << "size" << QJsonValue(0);
    QTest::newRow("没有校验值") << "sha256" << missing;
    QTest::newRow("校验值不完整") << "sha256" << QJsonValue("0123");
}

// 清单里的安装包缺少信息时没有办法下载和检查，当成还没有准备好。
void UpdateSafetyTest::incompleteReleaseIsRejected()
{
    QFETCH(QString, key);
    QFETCH(QJsonValue, value);
    platform::HttpResponse release = latestRelease("0.2.0");
    QJsonObject manifest = QJsonDocument::fromJson(release.body).object();
    QJsonObject packages = manifest["packages"].toObject();
    QJsonObject package = packages[kPlatform].toObject();
    // 值是 Undefined 时去掉这一项。
    package[key] = value;
    packages[kPlatform] = package;
    manifest["packages"] = packages;
    release.body = QJsonDocument(manifest).toJson();

    openSettingsPage("更新");
    checkNow();
    FakeHttpRequest::answer(release);
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(problem(), "检查失败：0.2.0 的安装包还没有准备好，过一会儿再试");
    QVERIFY(!isUpdateOffered());
}

// 安装包有上百 MB，收到一部分就写进文件，不等全部收完。
void UpdateSafetyTest::packageIsSavedWhileDownloading()
{
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    for (const int size : {60, 60, 150}) {
        FakeHttpRequest::receive(kPackage.first(size));
        const QFileInfoList files = QDir(FakeInstaller::folder).entryInfoList(QDir::Files);
        QCOMPARE(files.size(), 1);
        // Windows 上还开着的文件，从文件夹里看到的大小不是最新的，所以读出内容来比较。
        QFile saved(files.first().filePath());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), kPackage.first(size));
    }
}

void UpdateSafetyTest::unusedPackageIsRemoved_data()
{
    QTest::addColumn<std::function<void()>>("stop");
    QTest::newRow("关掉自动下载") << std::function<void()>([this] { m_updater->setDownloadsAutomatically(false); });
    QTest::newRow("退出") << std::function<void()>([this] { m_updater.reset(); });
    QTest::newRow("下载中断") << std::function<void()>([] { FakeHttpRequest::answer({.error = "网络连接已中断。"}); });
    QTest::newRow("安装包删掉了") << std::function<void()>(
        [] { FakeHttpRequest::answer({.status = 404, .body = "Not Found" + QByteArray(100, '.')}); });
    QTest::newRow("内容不对") << std::function<void()>(
        [] { FakeHttpRequest::answer({.status = 200, .body = QByteArray(200, 'x')}); });
    QTest::newRow("内容不完整") << std::function<void()>(
        [] { FakeHttpRequest::answer({.status = 200, .body = kPackage.chopped(1)}); });
}

// 没有下载完，或者下载的不对时，不在磁盘上留下没有用的文件。
void UpdateSafetyTest::unusedPackageIsRemoved()
{
    QFETCH(std::function<void()>, stop);
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    FakeHttpRequest::receive(kPackage.first(60));
    QVERIFY(QFileInfo::exists(FakeInstaller::folder));
    stop();
    QVERIFY(!FakeHttpRequest::current);
    QVERIFY(!FakeInstaller::current);
    QVERIFY(!QFileInfo::exists(FakeInstaller::folder));
}

// 安装包保存不下来时，不用等全部下载完就告诉用户。
void UpdateSafetyTest::failedSavingIsExplained()
{
    // 这个位置已经有一个同名的文件，建不了文件夹。
    const QString occupied = m_dataDir.filePath("不是文件夹");
    QFile file(occupied);
    QVERIFY(file.open(QIODevice::WriteOnly));
    FakeInstaller::folder = occupied + "/更新";
    openSettingsPage("更新");
    checkNow();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    FakeHttpRequest::receive(kPackage.first(60));
    QVERIFY(!FakeHttpRequest::current);
    QVERIFY2(problem().startsWith("下载失败：") && problem().size() > 5, qPrintable(problem()));
    QVERIFY(isUpdateOffered());

    // 能保存以后再试一次。
    FakeInstaller::folder = m_dataDir.filePath("更新");
    clickPushButton(m_settings.get(), "立即更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    QCOMPARE(problem(), "");
    QVERIFY(FakeInstaller::current);
}

static const bool registered = registerTest<UpdateSafetyTest>();

#include "UpdateSafetyTest.moc"
