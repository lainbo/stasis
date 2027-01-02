#include "settings/BackupPage.h"

#include "config/Backup.h"
#include "output/SaveDialog.h"
#include "settings/PageLayout.h"
#include "ui/Alerts.h"
#include "ui/Icon.h"

#include <QAction>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace stasis::settings {

namespace {

// 填写帐户的框有多宽，几个上下对齐。
constexpr int kFieldWidth = 300;
// 文件对话框里只列出备份。
const QString kFileFilter = QStringLiteral("JSON (*.json)");
#ifdef Q_OS_MACOS
constexpr QLatin1StringView kThisSystem("Mac");
constexpr QLatin1StringView kOtherSystem("Windows");
#else
constexpr QLatin1StringView kThisSystem("Windows");
constexpr QLatin1StringView kOtherSystem("Mac");
#endif

QLineEdit *addField(Card *card, const QString &name, const QString &objectName)
{
    auto *field = new QLineEdit(card);
    field->setObjectName(objectName);
    field->setFixedWidth(kFieldWidth);
    addRow(card, name, nullptr, field);
    return field;
}

} // namespace

BackupPage::BackupPage()
{
    createHeader(this, tr("settings.backup.title"), nullptr, tr("settings.backup.hint"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    QVBoxLayout *groups = content->contentLayout();

    m_restored = createDetail(tr("settings.backup.restored"), content->widget());
    m_restored->hide();
    groups->addWidget(m_restored);
    Card *file = addCard(groups);
    QPushButton *exportButton = createButton(tr("settings.backup.export.button"), file);
    connect(exportButton, &QPushButton::clicked, this, &BackupPage::exportFile);
    addRow(file, tr("settings.backup.export"), nullptr, exportButton);
    QPushButton *importButton = createButton(tr("settings.backup.import.button"), file);
    connect(importButton, &QPushButton::clicked, this, &BackupPage::importFile);
    addRow(file, tr("settings.backup.import"), nullptr, importButton);

    addGroup(groups, tr("settings.backup.server"), tr("settings.backup.server.hint"));
    m_status = createDetail({}, content->widget());
    m_status->hide();
    groups->addWidget(m_status);
    m_problem = createProblem(content->widget());
    groups->addWidget(m_problem);
    m_serverArea = new QWidget(content->widget());
    groups->addWidget(m_serverArea);
    groups->addStretch();
    auto *server = new QVBoxLayout(m_serverArea);
    server->setContentsMargins(0, 0, 0, 0);
    server->setSpacing(kSpacing);
    m_login = addCard(server);
    addLogin(m_login);
    m_account = addCard(server);
    addAccount(m_account);
    showServer(false);
}

void BackupPage::showRestored(bool usesOther)
{
    if (usesOther)
        m_restored->setText(m_restored->text() + u'\n'
                            + tr("settings.backup.restored.otherSystem").arg(kThisSystem, kOtherSystem));
    m_restored->show();
}

void BackupPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_server)
        return;
    if (std::optional<config::BackupServer::Account> account = config::BackupServer::savedAccount()) {
        openServer(*std::move(account), [this](const std::optional<QDateTime> &time) { showBackup(time); });
        showServer(true);
    }
}

void BackupPage::exportFile()
{
    const QString title = tr("settings.backup.export");
    const QString path = output::askSavePath(title, config::kBackupName, kFileFilter);
    if (path.isEmpty())
        return;
    QFile file(path);
    const QByteArray content = config::exportedSettings();
    // 不经过 QFile 的缓存，磁盘满了马上就知道。
    if (!file.open(QIODevice::WriteOnly | QIODevice::Unbuffered) || file.write(content) != content.size())
        output::showSaveError(tr("settings.backup.export.failed"), path);
}

void BackupPage::importFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("settings.backup.import"), {}, kFileFilter);
    if (path.isEmpty())
        return;
    QFile file(path);
    // 打不开时内容是空的，和选错了文件一样，都说读不出来。
    (void)file.open(QIODevice::ReadOnly);
    offer(file.readAll());
}

void BackupPage::offer(const QByteArray &content)
{
    const std::optional<QJsonObject> settings = config::readBackup(content);
    if (!settings) {
        ui::showWarning(tr("settings.backup.wrongFile"), tr("settings.backup.wrongFile.detail"));
        return;
    }
    if (!ui::confirm(tr("settings.backup.restore.confirm"), tr("settings.backup.restore.detail"),
                     tr("settings.backup.restore.action")))
        return;
    emit restored(config::restoreSettings(*settings));
}

void BackupPage::addLogin(Card *card)
{
    m_address = addField(card, tr("settings.backup.server.address"), QStringLiteral("address"));
    m_address->setPlaceholderText(tr("settings.backup.server.address.example"));
    m_user = addField(card, tr("settings.backup.server.user"), QStringLiteral("user"));
    m_password = addField(card, tr("settings.backup.server.password"), QStringLiteral("password"));
    m_showsPassword = m_password->addAction(QIcon(), QLineEdit::TrailingPosition);
    m_showsPassword->setCheckable(true);
    // 眼睛是 Qt 放在输入框里的按钮。
    m_password->findChild<QToolButton *>()->setCursor(Qt::PointingHandCursor);
    const auto showPassword = [this](bool shows) {
        m_password->setEchoMode(shows ? QLineEdit::Normal : QLineEdit::Password);
        // 图标和提示都是点了以后的效果。
        m_showsPassword->setIcon(ui::createIcon(shows ? QStringLiteral(":/icons/hide-password.svg")
                                                      : QStringLiteral(":/icons/show-password.svg")));
        m_showsPassword->setToolTip(shows ? tr("settings.backup.server.password.hide")
                                          : tr("settings.backup.server.password.show"));
    };
    showPassword(false);
    connect(m_showsPassword, &QAction::toggled, this, showPassword);
    QPushButton *button = createButton(tr("settings.backup.server.connect"), card);
    connect(button, &QPushButton::clicked, this, &BackupPage::connectServer);
    for (const QLineEdit *field : {m_address, m_user, m_password})
        connect(field, &QLineEdit::returnPressed, this, &BackupPage::connectServer);
    addRow(card, {}, nullptr, button);
}

void BackupPage::addAccount(Card *card)
{
    m_folder = createNote({}, card);
    QPushButton *disconnectButton = createButton(tr("settings.backup.server.disconnect"), card);
    connect(disconnectButton, &QPushButton::clicked, this, &BackupPage::disconnectServer);
    addRow(card, tr("settings.backup.server.folder"), m_folder, disconnectButton);
    QPushButton *uploadButton = createButton(tr("settings.backup.upload.button"), card);
    connect(uploadButton, &QPushButton::clicked, this, &BackupPage::upload);
    m_time = createNote({}, card);
    addRow(card, tr("settings.backup.upload"), m_time, uploadButton);
    m_restoreButton = createButton(tr("settings.backup.restore.button"), card);
    connect(m_restoreButton, &QPushButton::clicked, this, &BackupPage::download);
    addRow(card, tr("settings.backup.download"), nullptr, m_restoreButton);
    showBackup(std::nullopt);
}

void BackupPage::connectServer()
{
    const std::optional<QUrl> address = config::BackupServer::addressFrom(m_address->text());
    if (!address) {
        finish({}, tr("settings.backup.server.notAddress").arg(tr("settings.backup.server.address.example")));
        return;
    }
    openServer({.address = *address, .user = m_user->text(), .password = m_password->text()},
               [this](const std::optional<QDateTime> &time) {
                   if (const QString problem = config::BackupServer::saveAccount(m_server->account());
                       !problem.isEmpty()) {
                       finish({}, problem);
                       return;
                   }
                   m_password->clear();
                   m_showsPassword->setChecked(false);
                   showServer(true);
                   showBackup(time);
               });
}

void BackupPage::disconnectServer()
{
    config::BackupServer::forgetAccount();
    m_address->setText(m_server->account().address.toString());
    m_user->setText(m_server->account().user);
    m_server.reset();
    finish({});
    showServer(false);
}

void BackupPage::openServer(config::BackupServer::Account account,
                            std::function<void(const std::optional<QDateTime> &)> onOpened)
{
    m_server = std::make_unique<config::BackupServer>(std::move(account),
                                                      [this](const QString &problem) { finish({}, problem); });
    m_folder->setText(m_server->folder().toString());
    begin(tr("settings.backup.server.connecting"));
    m_server->open([this, onOpened = std::move(onOpened)](const std::optional<QDateTime> &time) {
        finish({});
        onOpened(time);
    });
}

void BackupPage::upload()
{
    begin(tr("settings.backup.uploading"));
    // 先打开文件夹，用户可能在别处删掉了它。
    m_server->open([this](const std::optional<QDateTime> &time) {
        if (!time) {
            replace({});
            return;
        }
        // 已有的备份里可能有另一个系统自己的设置，要留下来。不是 Stasis 的备份时直接换掉。
        m_server->download(
            [this](const QByteArray &content) { replace(config::readBackup(content).value_or(QJsonObject())); });
    });
}

void BackupPage::replace(const QJsonObject &previous)
{
    m_server->upload(config::exportedSettings(previous), [this] {
        finish(tr("settings.backup.uploaded"));
        showBackup(QDateTime::currentDateTime());
    });
}

void BackupPage::download()
{
    begin(tr("settings.backup.downloading"));
    m_server->download([this](const QByteArray &content) {
        finish({});
        // 网络请求的回调里不能弹出提示框，那样在它关上之前，系统不会再处理别的请求。
        QMetaObject::invokeMethod(this, [this, content] { offer(content); }, Qt::QueuedConnection);
    });
}

void BackupPage::showServer(bool isConnected)
{
    m_login->setVisible(!isConnected);
    m_account->setVisible(isConnected);
}

void BackupPage::showBackup(const std::optional<QDateTime> &time)
{
    if (!time)
        m_time->setText(tr("settings.backup.none"));
    else if (!time->isValid())
        m_time->setText(tr("settings.backup.exists"));
    else
        m_time->setText(tr("settings.backup.time").arg(time->toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
    m_restoreButton->setEnabled(time.has_value());
}

void BackupPage::begin(const QString &doing)
{
    m_serverArea->setEnabled(false);
    m_problem->hide();
    m_status->setText(doing);
    m_status->show();
}

void BackupPage::finish(const QString &done, const QString &problem)
{
    m_serverArea->setEnabled(true);
    m_status->setText(done);
    m_status->setVisible(!done.isEmpty());
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
}

} // namespace stasis::settings
