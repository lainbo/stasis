#include "settings/RecordingPage.h"

#include "output/RecordingOutput.h"
#include "settings/PageLayout.h"

#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>

namespace stasis::settings {

namespace {

constexpr int kDirectoryWidth = 230;

} // namespace

RecordingPage::RecordingPage()
{
    createHeader(this, tr("录屏"), nullptr, tr("录完点“完成”，自动保存到这个文件夹。"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    auto *card = new Card(content->widget());
    content->contentLayout()->addWidget(card);
    content->contentLayout()->addStretch();

    auto *row = new QWidget(card);
    QLabel *directory = createDetail({}, row);
    directory->setObjectName("recordingDirectory");
    directory->setFixedWidth(kDirectoryWidth);
    directory->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    // 放不下时省略中间，鼠标停在上面显示完整的位置。
    const auto show = [directory] {
        const QString path = QDir::toNativeSeparators(output::recordingDirectory());
        directory->setText(directory->fontMetrics().elidedText(path, Qt::ElideMiddle, kDirectoryWidth));
        directory->setToolTip(path);
    };
    show();
    auto *button = new QPushButton(tr("更改…"), row);
    connect(button, &QPushButton::clicked, this, [this, show] {
        const QString path = QFileDialog::getExistingDirectory(this, tr("录屏保存到"), output::recordingDirectory());
        if (path.isEmpty())
            return;
        output::setRecordingDirectory(path);
        show();
    });
    QGridLayout *layout = createRowLayout(row);
    layout->setColumnStretch(0, 1);
    layout->addWidget(new QLabel(tr("保存到"), row), 0, 0);
    layout->addWidget(directory, 0, 1);
    layout->addWidget(button, 0, 2);
    card->layout()->addWidget(row);
}

} // namespace stasis::settings
