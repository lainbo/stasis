#include "settings/PageLayout.h"

#include "ui/Colors.h"

#include <QCheckBox>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>

namespace stasis::settings {

namespace {

constexpr qreal kCardRadius = 10;
// 给说明问题的那一行留的位置，显示它时不出现滚动条。
constexpr int kProblemHeight = 28;

} // namespace

Card::Card(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
}

void Card::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(ui::withOpacity(palette().color(QPalette::WindowText), 0.05));
    painter.drawRoundedRect(rect(), kCardRadius, kCardRadius);
    for (int i = 1; i < layout()->count(); ++i) {
        const QRect row = layout()->itemAt(i)->geometry();
        painter.drawRect(row.left() + kCardRadius, row.top(), row.width() - 2 * kCardRadius, 1);
    }
}

ScrollingContent::ScrollingContent()
{
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(kMargin, 0, kMargin, kMargin);
    layout->setSpacing(kSpacing);
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWidget(content);
}

QVBoxLayout *ScrollingContent::contentLayout() const
{
    return static_cast<QVBoxLayout *>(widget()->layout());
}

QSize ScrollingContent::sizeHint() const
{
    return widget()->sizeHint() + QSize(0, kProblemHeight);
}

QLabel *createHeading(const QString &text, qreal scale, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * scale);
    font.setBold(true);
    label->setFont(font);
    return label;
}

QLabel *createDetail(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    auto *effect = new QGraphicsOpacityEffect(label);
    effect->setOpacity(kDetailOpacity);
    label->setGraphicsEffect(effect);
    return label;
}

QLabel *createProblem(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName("problem");
    QPalette palette;
    palette.setColor(QPalette::WindowText, ui::kPrimaryColor);
    label->setPalette(palette);
    label->hide();
    return label;
}

QGridLayout *createRowLayout(QWidget *row)
{
    auto *layout = new QGridLayout(row);
    layout->setContentsMargins(12, 6, 12, 6);
    layout->setHorizontalSpacing(12);
    layout->setVerticalSpacing(4);
    return layout;
}

QGridLayout *addOption(Card *card, QCheckBox *option)
{
    auto *row = new QWidget(card);
    // 和“外观”里的一样，布局不把按钮四周的空白算在外面。
    option->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    QGridLayout *layout = createRowLayout(row);
    layout->addWidget(option);
    card->layout()->addWidget(row);
    return layout;
}

QVBoxLayout *createHeader(QWidget *page, const QString &title, QPushButton *button, const QString &detail)
{
    auto *titleLayout = new QHBoxLayout;
    titleLayout->addWidget(createHeading(title, 1.4, page), 1);
    if (button)
        titleLayout->addWidget(button);
    auto *header = new QVBoxLayout;
    header->setContentsMargins(kMargin, kMargin, kMargin, 0);
    header->setSpacing(kSpacing);
    header->addLayout(titleLayout);
    header->addWidget(createDetail(detail, page));
    header->addSpacing(kSpacing);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(kSpacing);
    layout->addLayout(header);
    return header;
}

} // namespace stasis::settings
