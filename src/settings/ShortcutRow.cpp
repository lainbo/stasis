#include "settings/ShortcutRow.h"

#include "settings/Icon.h"
#include "settings/PageLayout.h"
#include "ui/ShortcutField.h"

#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPushButton>

#include <utility>

namespace stasis::settings {

namespace {

constexpr int kIconSpacing = 10;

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

// 只有图标的按钮，底色和其他按钮一样。
class IconButton : public QPushButton {
public:
    IconButton(const QString &path, QWidget *parent)
        : QPushButton(parent)
        , m_icon(path)
    {
        setFixedSize(sizeHint().height(), sizeHint().height());
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPushButton::paintEvent(event);
        QPainter painter(this);
        drawIcon(&painter, rect().center() - QRect(QPoint(), kIconSize).center(), m_icon,
                 palette().color(QPalette::WindowText));
    }

private:
    QIcon m_icon;
};

} // namespace

ShortcutRow::ShortcutRow(Command command, QWidget *parent)
    : QWidget(parent)
    , m_command(std::move(command))
    , m_field(new ui::ShortcutField(this))
    , m_restoreButton(new IconButton(QStringLiteral(":/icons/restore-default.svg"), this))
    , m_clearButton(createButton(tr("settings.shortcuts.clear"), this))
    , m_problem(createProblem(this))
{
    m_restoreButton->setObjectName("restore");
    const QString original = ui::shortcutText(m_command.defaultShortcut);
    m_restoreButton->setToolTip(original.isEmpty() ? tr("settings.shortcuts.restore.none")
                                                   : tr("settings.shortcuts.restore").arg(original));
    m_restoreButton->setAccessibleName(m_restoreButton->toolTip());
    // macOS 上点按钮默认不会移走焦点，正在等用户按键的框就不会取消。
    m_restoreButton->setFocusPolicy(Qt::StrongFocus);
    m_clearButton->setObjectName("clear");
    // 按下时焦点留在按键的框里，否则框会先取消，按钮跟着消失，点不中。
    m_clearButton->setFocusPolicy(Qt::ClickFocus);
    m_clearButton->setFocusProxy(m_field);
    m_clearButton->hide();

    QGridLayout *layout = createRowLayout(this);
    layout->setHorizontalSpacing(kIconSpacing);
    layout->setColumnStretch(1, 1);
    // 名称下面有说明时，两边的内容对齐到这两行的中间。
    const int lines = m_command.availability.isEmpty() ? 1 : 2;
    layout->addWidget(new Icon(m_command.icon, this), 0, 0, lines, 1);
    layout->addWidget(new QLabel(m_command.name, this), 0, 1);
    layout->addWidget(m_restoreButton, 0, 2, lines, 1);
    layout->addWidget(m_clearButton, 0, 3, lines, 1);
    layout->addWidget(m_field, 0, 4, lines, 1);
    if (!m_command.availability.isEmpty())
        layout->addWidget(createNote(m_command.availability, this), 1, 1);
    layout->addWidget(m_problem, 2, 1, 1, 4);

    const auto showShortcut = [this] {
        const QKeySequence shortcut = Shortcuts::shared()->shortcut(m_command);
        m_field->setShown(ui::shortcutText(shortcut));
        m_restoreButton->setVisible(shortcut != m_command.defaultShortcut);
    };
    showShortcut();
    connect(Shortcuts::shared(), &Shortcuts::changed, this, showShortcut);
    connect(m_field, &ui::ShortcutField::recordingChanged, this, [this](bool recording) {
        m_problem->hide();
        m_clearButton->setVisible(recording && !Shortcuts::shared()->shortcut(m_command).isEmpty());
        emit recordingChanged(recording);
    });
    connect(m_field, &ui::ShortcutField::entered, this, &ShortcutRow::entered);
    connect(m_clearButton, &QPushButton::clicked, this, [this] { emit entered({}); });
    connect(m_restoreButton, &QPushButton::clicked, this, &ShortcutRow::restoreRequested);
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
