#include "settings/ShortcutRow.h"

#include "settings/Icon.h"
#include "ui/Colors.h"
#include "ui/ShortcutField.h"

#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPushButton>

#include <utility>

namespace stasis::settings {

namespace {

class Icon : public QWidget {
public:
    Icon(const QString &path, QWidget *parent)
        : QWidget(parent)
        , m_icon(path)
    {
        setFixedSize(kIconSize);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        drawIcon(&painter, {}, m_icon, palette().color(QPalette::WindowText));
    }

private:
    QIcon m_icon;
};

} // namespace

ShortcutRow::ShortcutRow(Command command, QWidget *parent)
    : QWidget(parent)
    , m_command(std::move(command))
    , m_field(new ui::ShortcutField(this))
    , m_clearButton(new QPushButton(tr("清除"), this))
    , m_problem(new QLabel(this))
{
    m_clearButton->setObjectName("clear");
    // 按下时焦点留在按键的框里，否则框会先取消，按钮跟着消失，点不中。
    m_clearButton->setFocusPolicy(Qt::ClickFocus);
    m_clearButton->setFocusProxy(m_field);
    m_clearButton->hide();
    m_problem->setObjectName("problem");
    QPalette palette;
    palette.setColor(QPalette::WindowText, ui::kPrimaryColor);
    m_problem->setPalette(palette);
    m_problem->hide();

    auto *layout = new QGridLayout(this);
    layout->setContentsMargins(12, 6, 12, 6);
    layout->setHorizontalSpacing(12);
    layout->setVerticalSpacing(4);
    layout->setColumnStretch(1, 1);
    layout->addWidget(new Icon(m_command.icon, this), 0, 0);
    layout->addWidget(new QLabel(m_command.name, this), 0, 1);
    // macOS 的按钮画得比布局给的位置低一点，靠上放才和右边的框对齐。
    layout->addWidget(m_clearButton, 0, 2, Qt::AlignTop);
    layout->addWidget(m_field, 0, 3);
    layout->addWidget(m_problem, 1, 1, 1, 3);

    const auto showShortcut = [this] { m_field->setShortcut(Shortcuts::shared()->shortcut(m_command)); };
    showShortcut();
    connect(Shortcuts::shared(), &Shortcuts::changed, this, showShortcut);
    connect(m_field, &ui::ShortcutField::recordingChanged, this, [this](bool recording) {
        m_problem->hide();
        m_clearButton->setVisible(recording && !Shortcuts::shared()->shortcut(m_command).isEmpty());
        emit recordingChanged(recording);
    });
    connect(m_field, &ui::ShortcutField::entered, this, &ShortcutRow::entered);
    connect(m_clearButton, &QPushButton::clicked, this, [this] { emit entered({}); });
}

void ShortcutRow::accept(const QKeySequence &shortcut)
{
    Shortcuts::shared()->setShortcut(m_command, shortcut);
    m_field->stop();
}

void ShortcutRow::showProblem(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->show();
}

} // namespace stasis::settings
