#include "settings/CapturePage.h"

#include "capture/CaptureHistory.h"
#include "capture/ScreenshotArchive.h"
#include "capture/Shortcuts.h"
#include "output/ImageOutput.h"
#include "settings/PageLayout.h"
#include "settings/Segments.h"
#include "ui/Alerts.h"
#include "ui/ShortcutField.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>

namespace stasis::settings {

namespace {

// 选数量的控件至少这么宽，几个上下对齐。
constexpr int kNumberWidth = 124;

// 滚动这一页时鼠标经过它，数量不变，页面接着滚。改小会马上删掉较早的截图，找不回来。
class NumberBox : public QSpinBox {
public:
    explicit NumberBox(QWidget *parent)
        : QSpinBox(parent)
    {
        // 滚轮也不会让光标进到里面。
        setFocusPolicy(Qt::StrongFocus);
    }

protected:
    void wheelEvent(QWheelEvent *event) override { event->ignore(); }
};

// 怎样打开截过的图接着改，写着用户现在设置的快捷键。
QString historyHint()
{
    const QKeySequence shortcut = Shortcuts::shared()->shortcut(earlierCaptureCommand());
    if (shortcut.isEmpty())
        return CapturePage::tr("settings.screenshots.history.noShortcut");
    return CapturePage::tr("settings.screenshots.history.hint").arg(ui::shortcutText(shortcut));
}

// 在 card 里加一行，右边选 1 到 max 的数量。text 是数量和它前后的文字。
QSpinBox *addNumber(Card *card, const QString &name, const QString &text, int max, int value, const QString &note)
{
    auto *number = new NumberBox(card);
    number->setMinimumWidth(kNumberWidth);
    number->setAlignment(Qt::AlignCenter);
    number->setRange(1, max);
    // 数量前后的文字，语言不同位置也不同。
    number->setPrefix(text.section(QStringLiteral("%1"), 0, 0));
    number->setSuffix(text.section(QStringLiteral("%1"), 1));
    number->setValue(value);
    // 输入完才生效。改小会丢掉较早的截图，输入 15 时不能先当成 1。
    number->setKeyboardTracking(false);
    addRow(card, name, createNote(note, card), number);
    return number;
}

} // namespace

CapturePage::CapturePage(CaptureHistory &history, ScreenshotArchive &archive)
{
    createHeader(this, tr("settings.screenshots.title"), nullptr);
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    QVBoxLayout *groups = content->contentLayout();

    addGroup(groups, tr("settings.archive"), tr("settings.archive.hint"));
    Card *archiveCard = addCard(groups);
    QCheckBox *archiveOption = addOption(archiveCard, tr("settings.archive.enabled"));
    archiveOption->setChecked(archive.isEnabled());
    // 旁白切换开关时没有 clicked()，这一页都用 toggled()。
    connect(archiveOption, &QCheckBox::toggled, this, [&archive](bool on) { archive.setEnabled(on); });
    QSpinBox *days = addNumber(archiveCard, tr("settings.archive.days"), tr("settings.archive.days.value"),
                               ScreenshotArchive::kMaxDays, archive.days(), tr("settings.archive.days.hint"));
    days->setObjectName(QStringLiteral("archiveDays"));
    connect(days, &QSpinBox::valueChanged, this, [&archive](int value) { archive.setDays(value); });
    QSpinBox *count = addNumber(archiveCard, tr("settings.screenshots.keep"), tr("settings.screenshots.keep.value"),
                                ScreenshotArchive::kMaxLimit, archive.limit(), tr("settings.archive.limit.hint"));
    count->setObjectName(QStringLiteral("archiveLimit"));
    connect(count, &QSpinBox::valueChanged, this, [&archive](int value) { archive.setLimit(value); });
    auto *clear = new QPushButton(tr("settings.archive.clear.button"), archiveCard);
    connect(clear, &QPushButton::clicked, this, [&archive] {
        if (ui::confirm(tr("settings.archive.clear.confirm"), tr("settings.archive.clear.detail"),
                        tr("settings.archive.clear.action")))
            archive.clear();
    });
    addRow(archiveCard, tr("settings.archive.clear"), nullptr, clear);

    QLabel *hint = addGroup(groups, tr("settings.screenshots.history"), historyHint());
    connect(Shortcuts::shared(), &Shortcuts::changed, hint, [hint] { hint->setText(historyHint()); });
    QSpinBox *limit = addNumber(addCard(groups), tr("settings.screenshots.keep"), tr("settings.screenshots.keep.value"),
                                CaptureHistory::kMaxLimit, history.limit(),
                                tr("settings.screenshots.keep.hint").arg(CaptureHistory::kMaxLimit));
    limit->setObjectName(QStringLiteral("historyLimit"));
    connect(limit, &QSpinBox::valueChanged, this, [&history](int value) { history.setLimit(value); });

    addGroup(groups, tr("settings.screenshots.save"));
    Card *saveCard = addCard(groups);
    QCheckBox *directOption = addOption(saveCard, tr("settings.screenshots.saveDirectly"));
    directOption->setChecked(output::savesDirectly());
    QCheckBox *copiesOption = addOption(saveCard, tr("settings.screenshots.saveCopies"));
    copiesOption->setChecked(output::savesCopies());
    QLabel *directory =
        addDirectory(saveCard, tr("settings.screenshots.directory"), output::imageDirectory, output::setImageDirectory);
    directory->setObjectName("imageDirectory");
    // 两个都没有打开时，用不到这个文件夹。
    const auto refresh = [row = directory->parentWidget()] {
        row->setEnabled(output::savesDirectly() || output::savesCopies());
    };
    refresh();
    connect(directOption, &QCheckBox::toggled, this, [refresh](bool on) {
        output::setSavesDirectly(on);
        refresh();
    });
    connect(copiesOption, &QCheckBox::toggled, this, [refresh](bool on) {
        output::setSavesCopies(on);
        refresh();
    });

    addGroup(groups, tr("settings.screenshots.format"), tr("settings.screenshots.format.hint"));
    Card *formatCard = addCard(groups);
    groups->addStretch();
    const QList<output::ImageFormat> formats = output::imageFormats();
    QStringList names;
    for (const output::ImageFormat &format : formats)
        names.append(format.name);
    const auto chosen = std::ranges::find(formats, output::defaultImageFormat(), &output::ImageFormat::suffix);
    QLabel *note = createNote(tr(chosen->detailKey), formatCard);
    note->setObjectName("formatDetail");
    auto *choices = new Segments(names, int(chosen - formats.begin()), formatCard);
    connect(choices, &Segments::chosen, this, [formats, note](int index) {
        output::setDefaultImageFormat(formats[index].suffix);
        note->setText(tr(formats[index].detailKey));
    });
    addRow(formatCard, tr("settings.screenshots.format.name"), note, choices);
}

} // namespace stasis::settings
