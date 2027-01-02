#include "settings/MosaicPage.h"

#include "capture/MosaicRules.h"
#include "settings/PageLayout.h"

#include <QApplication>
#include <QFontDatabase>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

#include <algorithm>
#include <utility>

namespace stasis::settings {

namespace {

QFont ruleFont()
{
#ifdef Q_OS_WIN
    // 系统默认的等宽字体是 Courier New，笔画很细。Consolas 里没有中文，中文用界面的字体。
    QFont font = QApplication::font();
    font.setPixelSize(kTextSize);
    font.setFamilies({QStringLiteral("Consolas"), font.family()});
    return font;
#else
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(kTextSize - 1);
    return font;
#endif
}

} // namespace

MosaicPage::MosaicPage()
    : m_content(new ScrollingContent)
    , m_card(new Card(m_content->widget()))
{
    QPushButton *addButton = createButton(tr("settings.mosaic.add"), this);
    connect(addButton, &QPushButton::clicked, this, &MosaicPage::addRule);
    createHeader(this, tr("settings.mosaic.title"), addButton, tr("settings.mosaic.hint"));
    layout()->addWidget(m_content);

    for (const QString &rule : mosaicRules())
        addRow(rule);
    if (m_fields.isEmpty())
        addRow({});

    QVBoxLayout *layout = m_content->contentLayout();
    layout->addWidget(m_card);
    addGroup(layout, tr("settings.mosaic.guide"), tr("settings.mosaic.guide.hint"));
    Card *guide = addCard(layout);
    layout->addStretch();
    auto *examples = new QWidget(guide);
    guide->layout()->addWidget(examples);
    QGridLayout *grid = createRowLayout(examples);
    grid->setColumnStretch(1, 1);
    grid->setVerticalSpacing(6);
    for (const auto &[rule, meaning] : {
             std::pair(tr("settings.mosaic.example.words"), tr("settings.mosaic.example.words.meaning")),
             std::pair(QStringLiteral(R"(EMP-\d{6})"), tr("settings.mosaic.example.digits.meaning")),
             std::pair(exampleMosaicRule(), tr("settings.mosaic.example.group.meaning")),
             std::pair(tr("settings.mosaic.example.any"), tr("settings.mosaic.example.any.meaning")),
             std::pair(QStringLiteral(R"(v1\.0)"), tr("settings.mosaic.example.symbol.meaning")),
         }) {
        auto *example = new QLabel(rule, examples);
        example->setFont(ruleFont());
        const int row = grid->rowCount();
        grid->addWidget(example, row, 0);
        grid->addWidget(createDetail(meaning, examples), row, 1);
    }
}

void MosaicPage::addRule()
{
    const auto empty = std::ranges::find_if(m_fields, [](const QLineEdit *field) { return field->text().isEmpty(); });
    QLineEdit *field = empty == m_fields.end() ? addRow({}) : *empty;
    field->setFocus();
    // 传输入框时只保证光标露出来，框的下边缘可能被挡住，所以传整行。
    m_content->scrollTo(field->parentWidget());
}

QLineEdit *MosaicPage::addRow(const QString &rule)
{
    auto *row = new QWidget(m_card);
    auto *field = new QLineEdit(rule, row);
    field->setFont(ruleFont());
    field->setPlaceholderText(tr("settings.mosaic.placeholder").arg(exampleMosaicRule()));
    QPushButton *deleteButton = createButton(tr("settings.mosaic.delete"), row);
    // 空的框没有可删的，隐藏时留着位置，开始输入后框的宽度不变。
    QSizePolicy policy = deleteButton->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    deleteButton->setSizePolicy(policy);
    deleteButton->setVisible(!rule.isEmpty());
    QLabel *problem = createProblem(row);
    QGridLayout *layout = createRowLayout(row);
    layout->setColumnStretch(0, 1);
    layout->addWidget(field, 0, 0);
    layout->addWidget(deleteButton, 0, 1);
    layout->addWidget(problem, 1, 0, 1, 2);
    m_card->layout()->addWidget(row);
    // 布局默认稍后才显示它，那样现在就不能得到焦点，也滚动不到。
    row->show();
    m_fields.append(field);

    const auto check = [field, problem] {
        problem->setText(problemWithMosaicRule(field->text()));
        problem->setVisible(!problem->text().isEmpty());
    };
    check();
    connect(field, &QLineEdit::textChanged, deleteButton,
            [deleteButton](const QString &text) { deleteButton->setVisible(!text.isEmpty()); });
    connect(field, &QLineEdit::textEdited, this, [this, problem] {
        problem->hide();
        save();
    });
    connect(field, &QLineEdit::editingFinished, this, [field, check] {
        field->setText(field->text().trimmed());
        check();
    });
    connect(deleteButton, &QPushButton::clicked, this, [this, row, field] {
        m_fields.removeOne(field);
        m_card->layout()->removeWidget(row);
        row->hide();
        row->deleteLater();
        if (m_fields.isEmpty())
            addRow({});
        save();
    });
    return field;
}

void MosaicPage::save() const
{
    QStringList rules;
    for (const QLineEdit *field : m_fields) {
        if (const QString rule = field->text().trimmed(); !rule.isEmpty())
            rules.append(rule);
    }
    setMosaicRules(rules);
}

} // namespace stasis::settings
