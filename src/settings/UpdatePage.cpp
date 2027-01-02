#include "settings/UpdatePage.h"

#include "settings/PageLayout.h"
#include "update/Updater.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

namespace stasis::settings {

using update::Updater;

namespace {

// 更新说明和底板边缘的距离，和其他底板里的文字对齐。
constexpr qreal kNotesMargin = kRowMargin;
// 更新说明里的每级列表比上一级靠右这么多。
constexpr qreal kNotesIndent = 18;

} // namespace

UpdatePage::UpdatePage(Updater *updater)
    : m_updater(updater)
    , m_checkButton(createButton(tr("settings.updates.check"), this))
{
    m_checkButton->setObjectName("check");
    createHeader(this, tr("settings.updates.title"), m_checkButton,
                 tr("settings.updates.version").arg(QCoreApplication::applicationVersion()));
    auto *content = new QVBoxLayout;
    content->setContentsMargins(kMargin, 0, kMargin, kMargin);
    content->setSpacing(kSpacing);
    static_cast<QVBoxLayout *>(layout())->addLayout(content);

    Card *card = addCard(content);
    auto *row = new QWidget(card);
    m_status = new QLabel(row);
    m_status->setObjectName("status");
    m_status->setWordWrap(true);
    m_updateButton = createButton({}, row);
    m_updateButton->setObjectName("update");
    m_effect = createDetail({}, row);
    m_effect->setObjectName("effect");
    m_progress = new QProgressBar(row);
    m_problem = createProblem(row);
    QGridLayout *rowLayout = createRowLayout(row);
    rowLayout->setColumnStretch(0, 1);
    rowLayout->addWidget(m_status, 0, 0);
    rowLayout->addWidget(m_updateButton, 0, 1);
    rowLayout->addWidget(m_effect, 1, 0, 1, 2);
    rowLayout->addWidget(m_progress, 2, 0, 1, 2);
    rowLayout->addWidget(m_problem, 3, 0, 1, 2);
    card->layout()->addWidget(row);

    Card *options = addCard(content);
    m_downloadOption = addOption(options, tr("settings.updates.downloadAutomatically"));
    m_installOption = addOption(options, tr("settings.updates.installAutomatically"),
                                tr("settings.updates.installAutomatically.hint"));

    m_notesArea = new QWidget(this);
    auto *notesLayout = new QVBoxLayout(m_notesArea);
    notesLayout->setContentsMargins(0, kGroupSpacing - kSpacing, 0, 0);
    notesLayout->setSpacing(kSpacing);
    notesLayout->addWidget(createHeading(tr("settings.updates.notes"), kTextSize, m_notesArea));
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
    // 旁白切换它们时没有 clicked()。
    connect(m_downloadOption, &QCheckBox::toggled, updater, &Updater::setDownloadsAutomatically);
    connect(m_installOption, &QCheckBox::toggled, updater, &Updater::setInstallsAutomatically);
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
        return tr("settings.updates.unknown");
    case Updater::Stage::UpToDate:
        return tr("settings.updates.upToDate");
    case Updater::Stage::Available:
        return tr("settings.updates.available").arg(version);
    case Updater::Stage::Checking:
        return tr("settings.updates.checking");
    case Updater::Stage::Downloading:
        return tr("settings.updates.downloading").arg(version);
    case Updater::Stage::Installing:
        return tr("settings.updates.installing").arg(version);
    case Updater::Stage::Waiting:
        return m_updater->canUpdate() ? tr("settings.updates.ready").arg(version)
                                      : tr("settings.updates.readyLater").arg(version);
    }
    Q_UNREACHABLE_RETURN({});
}

void UpdatePage::refresh()
{
    const Updater::Stage stage = m_updater->stage();
    const bool canUpdate = m_updater->canUpdate();
    m_checkButton->setEnabled(m_updater->canCheck());
    m_status->setText(statusText());
    const bool isReady = stage >= Updater::Stage::Installing;
    m_updateButton->setText(isReady ? tr("settings.updates.restart") : tr("settings.updates.update"));
    m_updateButton->setVisible(canUpdate);
    m_effect->setText(isReady ? tr("settings.updates.restartEffect") : tr("settings.updates.updateEffect"));
    m_effect->setVisible(canUpdate);
    m_progress->setVisible(stage == Updater::Stage::Downloading);
    m_problem->setText(m_updater->problem());
    m_problem->setVisible(!m_problem->text().isEmpty());
    // 只是显示现在的设置，不算用户切换。
    const QSignalBlocker downloadBlocker(m_downloadOption);
    const QSignalBlocker installBlocker(m_installOption);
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
