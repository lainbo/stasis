#include "settings/RecordingPage.h"

#include "output/RecordingOutput.h"
#include "settings/PageLayout.h"

#include <QLabel>
#include <QVBoxLayout>

namespace stasis::settings {

RecordingPage::RecordingPage()
{
    createHeader(this, tr("录屏"), nullptr, tr("录完点“完成”，自动保存到这个文件夹。"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    auto *card = new Card(content->widget());
    content->contentLayout()->addWidget(card);
    content->contentLayout()->addStretch();

    addDirectory(card, tr("录屏保存到"), output::recordingDirectory, output::setRecordingDirectory)
        ->setObjectName("recordingDirectory");
}

} // namespace stasis::settings
