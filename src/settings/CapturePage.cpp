#include "settings/CapturePage.h"

#include "capture/CaptureHistory.h"
#include "settings/PageLayout.h"

#include <QGridLayout>
#include <QLabel>
#include <QSpinBox>

namespace stasis::settings {

CapturePage::CapturePage(CaptureHistory &history)
{
    createHeader(this, tr("截图"), nullptr, tr("截图时按 < 或 >，可以切换到以前的截图，接着编辑。"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    auto *card = new Card(content->widget());
    content->contentLayout()->addWidget(card);
    content->contentLayout()->addStretch();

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
}

} // namespace stasis::settings
