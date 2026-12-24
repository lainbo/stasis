#include "settings/MosaicPage.h"

#include "capture/MosaicRules.h"
#include "settings/PageLayout.h"

#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

#include <algorithm>
#include <utility>

namespace stasis::settings {

namespace {

// 输入框和右边的按钮一样高。
constexpr int kFieldHeight = 24;
// 输入框里的文字和左右两边的距离。
constexpr int kFieldPadding = 4;

QFont ruleFont()
{
#ifdef Q_OS_WIN
    // 系统默认的等宽字体是 Courier New，笔画很细。Consolas 里没有中文，中文用界面的字体。
    QFont font = QApplication::font();
    font.setFamilies({QStringLiteral("Consolas"), font.family()});
    return font;
#else
    return QFontDatabase::systemFont(QFontDatabase::FixedFont);
#endif
}

} // namespace

MosaicPage::MosaicPage()
    : m_content(new ScrollingContent)
    , m_card(new Card(m_content->widget()))
{
    auto *addButton = new QPushButton(tr("添加规则"), this);
    connect(addButton, &QPushButton::clicked, this, &MosaicPage::addRule);
    createHeader(this, tr("智能打码"), addButton, tr("电话、邮箱等会自动盖住，还想盖住别的就加规则。"));
    layout()->addWidget(m_content);

    for (const QString &rule : mosaicRules())
        addRow(rule);
    if (m_fields.isEmpty())
        addRow({});

    QWidget *content = m_content->widget();
    auto *guide = new Card(content);
    auto *examples = new QWidget(guide);
    guide->layout()->addWidget(examples);
    QGridLayout *grid = createRowLayout(examples);
    grid->setColumnStretch(1, 1);
    for (const auto &[rule, meaning] : {
             std::pair(QStringLiteral(R"(张三|李四)"), tr("文字直接写，| 表示“或者”")),
             std::pair(QStringLiteral(R"(EMP-\d{6})"), tr("EMP- 和后面的 6 个数字")),
             std::pair(exampleMosaicRule(), tr("有括号时，只盖括号里的")),
             std::pair(QStringLiteral(R"(项目.*)"), tr(".* 是任意内容，只写 * 不行")),
             std::pair(QStringLiteral(R"(v1\.0)"), tr("要找符号本身，前面加 \\")),
         }) {
        auto *example = new QLabel(rule, examples);
        example->setFont(ruleFont());
        const int row = grid->rowCount();
        grid->addWidget(example, row, 0);
        grid->addWidget(createDetail(meaning, examples), row, 1);
    }

    QVBoxLayout *layout = m_content->contentLayout();
    layout->addWidget(m_card);
    layout->addSpacing(kGroupSpacing);
    layout->addWidget(createHeading(tr("怎么写"), 1, content));
    layout->addWidget(createDetail(tr("用 PCRE 正则表达式，和 JavaScript 的写法基本一样。\n"
                                      "两边不加 /，末尾不加 i、g。不区分大小写。"),
                                   content));
    layout->addWidget(guide);
    layout->addStretch();
}

void MosaicPage::addRule()
{
    const auto empty = std::ranges::find_if(m_fields, [](const QLineEdit *field) { return field->text().isEmpty(); });
    QLineEdit *field = empty == m_fields.end() ? addRow({}) : *empty;
    field->setFocus();
    // 新的一行排好位置以后才能滚动到它。
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    // 传输入框时只保证光标露出来，框的下边缘可能被挡住，所以传整行。
    m_content->ensureWidgetVisible(field->parentWidget());
}

QLineEdit *MosaicPage::addRow(const QString &rule)
{
    auto *row = new QWidget(m_card);
    auto *field = new QLineEdit(rule, row);
    field->setFont(ruleFont());
    field->setFixedHeight(kFieldHeight);
    field->setTextMargins(kFieldPadding, 0, kFieldPadding, 0);
    field->setPlaceholderText(tr("例如 %1").arg(exampleMosaicRule()));
    auto *deleteButton = new QPushButton(tr("删除"), row);
    // 空的框没有可删的，隐藏时留着位置，开始输入后框的宽度不变。
    QSizePolicy policy = deleteButton->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    deleteButton->setSizePolicy(policy);
    deleteButton->setVisible(!rule.isEmpty());
    QLabel *problem = createProblem(row);
    QGridLayout *layout = createRowLayout(row);
    layout->setColumnStretch(0, 1);
    layout->addWidget(field, 0, 0);
    // macOS 的按钮画得比布局给的位置低一点，靠上放才和左边的框对齐。
    layout->addWidget(deleteButton, 0, 1, Qt::AlignTop);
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
