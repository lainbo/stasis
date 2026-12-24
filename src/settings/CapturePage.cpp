#include "settings/CapturePage.h"

#include "capture/CaptureHistory.h"
#include "output/ImageOutput.h"
#include "settings/PageLayout.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSpinBox>

namespace stasis::settings {

namespace {

// 格式的名称这一列的宽度，右边的说明上下对齐。
constexpr int kFormatNameWidth = 70;

} // namespace

CapturePage::CapturePage(CaptureHistory &history)
{
    createHeader(this, tr("截图"), nullptr, tr("截图时按 < 或 >，可以切换到以前的截图，接着编辑。"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    auto *card = new Card(content->widget());
    content->contentLayout()->addWidget(card);

    auto *row = new QWidget(card);
    auto *limit = new QSpinBox(row);
    limit->setRange(1, CaptureHistory::kMaxLimit);
    limit->setSuffix(tr(" 张"));
    limit->setValue(history.limit());
    // 输入完才生效。改小会丢掉以前的截图，输入 15 时不能先当成 1。
    limit->setKeyboardTracking(false);
    connect(limit, &QSpinBox::valueChanged, this, [&history](int value) { history.setLimit(value); });
    QGridLayout *layout = createRowLayout(row);
    layout->setColumnStretch(0, 1);
    layout->addWidget(new QLabel(tr("最多记住"), row), 0, 0);
    layout->addWidget(limit, 0, 1);
    layout->addWidget(createDetail(tr("1 到 %1 张。5K 屏幕每张约占 56 MB 内存。").arg(CaptureHistory::kMaxLimit), row),
                      1, 0, 1, 2);
    card->layout()->addWidget(row);

    content->contentLayout()->addSpacing(kGroupSpacing);
    content->contentLayout()->addWidget(createHeading(tr("保存截图"), 1, content->widget()));
    auto *saveCard = new Card(content->widget());
    content->contentLayout()->addWidget(saveCard);
    auto *directOption = new QCheckBox(tr("直接保存，不弹出对话框"));
    directOption->setChecked(output::savesDirectly());
    addOption(saveCard, directOption);
    auto *copiesOption = new QCheckBox(tr("复制时也保存一份"));
    copiesOption->setChecked(output::savesCopies());
    addOption(saveCard, copiesOption);
    QLabel *directory = addDirectory(saveCard, tr("截图保存到"), output::imageDirectory, output::setImageDirectory);
    directory->setObjectName("imageDirectory");
    // 两个都没有勾选时，用不到这个文件夹。
    const auto refresh = [row = directory->parentWidget()] {
        row->setEnabled(output::savesDirectly() || output::savesCopies());
    };
    refresh();
    connect(directOption, &QCheckBox::clicked, this, [refresh](bool on) {
        output::setSavesDirectly(on);
        refresh();
    });
    connect(copiesOption, &QCheckBox::clicked, this, [refresh](bool on) {
        output::setSavesCopies(on);
        refresh();
    });

    content->contentLayout()->addSpacing(kGroupSpacing);
    content->contentLayout()->addWidget(createHeading(tr("默认保存格式"), 1, content->widget()));
    content->contentLayout()->addWidget(createDetail(tr("弹出保存对话框时，还可以换成别的。"), content->widget()));
    auto *formatCard = new Card(content->widget());
    content->contentLayout()->addWidget(formatCard);
    content->contentLayout()->addStretch();
    auto *formats = new QButtonGroup(this);
    for (const output::ImageFormat &format : output::imageFormats()) {
        auto *formatRow = new QWidget(formatCard);
        auto *button = new QRadioButton(format.name, formatRow);
        button->setFixedWidth(kFormatNameWidth);
        button->setChecked(format.suffix == output::defaultImageFormat());
        // 和“外观”里的一样，布局不把按钮四周的空白算在外面。
        button->setAttribute(Qt::WA_LayoutUsesWidgetRect);
        formats->addButton(button);
        connect(button, &QRadioButton::clicked, this,
                [suffix = format.suffix] { output::setDefaultImageFormat(suffix); });
        QGridLayout *formatLayout = createRowLayout(formatRow);
        formatLayout->setColumnStretch(1, 1);
        formatLayout->addWidget(button, 0, 0);
        formatLayout->addWidget(createDetail(format.detail, formatRow), 0, 1);
        formatCard->layout()->addWidget(formatRow);
    }
}

} // namespace stasis::settings
