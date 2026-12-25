#include "settings/UpdatePage.h"

#include "settings/PageLayout.h"
#include "update/Updater.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

namespace stasis::settings {

using update::Updater;

namespace {

// 更新说明和底板边缘的距离，和其他底板里的文字对齐。
constexpr qreal kNotesMargin = 12;
// 更新说明里的每级列表比上一级靠右这么多。
constexpr qreal kNotesIndent = 18;

} // namespace

UpdatePage::UpdatePage(Updater *updater)
    : m_updater(updater)
    , m_checkButton(new QPushButton(tr("检查更新"), this))
    , m_downloadOption(new QCheckBox(tr("自动下载更新")))
    , m_installOption(new QCheckBox(tr("自动安装更新")))
{
    m_checkButton->setObjectName("check");
    createHeader(this, tr("更新"), m_checkButton, tr("当前版本 %1").arg(QCoreApplication::applicationVersion()));
    auto *content = new QVBoxLayout;
    content->setContentsMargins(kMargin, 0, kMargin, kMargin);
    content->setSpacing(kSpacing);
    static_cast<QVBoxLayout *>(layout())->addLayout(content);

    auto *card = new Card(this);
    auto *row = new QWidget(card);
    m_status = new QLabel(row);
    m_status->setObjectName("status");
    m_updateButton = new QPushButton(tr("更新并重新启动"), row);
    m_updateButton->setObjectName("update");
    m_effect = createDetail(tr("固定在屏幕上的图片，重新启动后不会保留。"), row);
    m_progress = new QProgressBar(row);
    m_problem = createProblem(row);
    m_problem->setWordWrap(true);
    QGridLayout *rowLayout = createRowLayout(row);
    rowLayout->setColumnStretch(0, 1);
    rowLayout->addWidget(m_status, 0, 0);
    rowLayout->addWidget(m_updateButton, 0, 1);
    rowLayout->addWidget(m_effect, 1, 0, 1, 2);
    rowLayout->addWidget(m_progress, 2, 0, 1, 2);
    rowLayout->addWidget(m_problem, 3, 0, 1, 2);
    card->layout()->addWidget(row);
    content->addWidget(card);

    auto *options = new Card(this);
    addOption(options, m_downloadOption);
    QLabel *installHint = createDetail(tr("几分钟没有截图，也没有开着设置和固定的图片时，安装并重新启动。"), options);
    installHint->setWordWrap(true);
    addOption(options, m_installOption)->addWidget(installHint);
    content->addWidget(options);

    m_notesArea = new QWidget(this);
    auto *notesLayout = new QVBoxLayout(m_notesArea);
    notesLayout->setContentsMargins(0, kGroupSpacing, 0, 0);
    notesLayout->setSpacing(kSpacing);
    notesLayout->addWidget(createHeading(tr("更新说明"), 1, m_notesArea));
    auto *notesCard = new Card(m_notesArea);
    m_notes = new QTextBrowser(notesCard);
    m_notes->setFrameShape(QFrame::NoFrame);
    m_notes->viewport()->setAutoFillBackground(false);
    m_notes->document()->setDocumentMargin(kNotesMargin);
    m_notes->document()->setIndentWidth(kNotesIndent);
    m_notes->setOpenExternalLinks(true);
    notesCard->layout()->addWidget(m_notes);
    notesLayout->addWidget(notesCard);
    content->addWidget(m_notesArea, 1);
    content->addStretch();

    connect(m_checkButton, &QPushButton::clicked, updater, &Updater::check);
    connect(m_updateButton, &QPushButton::clicked, updater, &Updater::update);
    connect(m_downloadOption, &QCheckBox::clicked, updater, &Updater::setDownloadsAutomatically);
    connect(m_installOption, &QCheckBox::clicked, updater, &Updater::setInstallsAutomatically);
    connect(updater, &Updater::changed, this, &UpdatePage::refresh);
    connect(updater, &Updater::progressed, m_progress, &QProgressBar::setValue);
    m_progress->setValue(updater->progress());
    refresh();
}

QString UpdatePage::statusText() const
{
    const QString version = m_updater->newVersion();
    switch (m_updater->stage()) {
    case Updater::Stage::Unknown:
        return tr("点“检查更新”，看看有没有新版本");
    case Updater::Stage::UpToDate:
        return tr("已经是最新版本");
    case Updater::Stage::Available:
        return tr("有新版本 %1").arg(version);
    case Updater::Stage::Checking:
        return tr("正在检查…");
    case Updater::Stage::Downloading:
        return tr("正在下载 %1…").arg(version);
    case Updater::Stage::Installing:
        return tr("正在安装 %1…").arg(version);
    case Updater::Stage::Waiting:
        return m_updater->canUpdate() ? tr("%1 已经下载好").arg(version)
                                      : tr("%1 已经准备好，截图或录屏结束后自动更新").arg(version);
    }
    Q_UNREACHABLE_RETURN({});
}

void UpdatePage::refresh()
{
    const Updater::Stage stage = m_updater->stage();
    const bool canUpdate = m_updater->canUpdate();
    m_checkButton->setEnabled(m_updater->canCheck());
    m_status->setText(statusText());
    m_updateButton->setVisible(canUpdate);
    m_effect->setVisible(canUpdate);
    m_progress->setVisible(stage == Updater::Stage::Downloading);
    m_problem->setText(m_updater->problem());
    m_problem->setVisible(!m_problem->text().isEmpty());
    m_downloadOption->setChecked(m_updater->downloadsAutomatically());
    m_installOption->setChecked(m_updater->installsAutomatically());
    m_installOption->setEnabled(m_updater->downloadsAutomatically());
    // 重新设置内容会回到开头，内容没变时保持用户看到的地方。
    if (const QString notes = m_updater->releaseNotes(); notes != m_shownNotes) {
        m_shownNotes = notes;
        m_notes->setMarkdown(notes);
    }
    m_notesArea->setVisible(!m_shownNotes.isEmpty());
}

} // namespace stasis::settings
