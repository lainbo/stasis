#include "ui/AccessGuide.h"

#include "platform/SystemSettings.h"
#include "platform/Translation.h"
#include "platform/WindowDetection.h"
#include "platform/Windowing.h"
#include "ui/Icon.h"
#include "ui/Panel.h"
#include "ui/PanelShadow.h"

#include <QAction>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>

namespace stasis::ui {

using namespace std::chrono_literals;
using platform::tr;

namespace {

// 步骤的文字在这个宽度换行。再宽的话，系统设置在 1440 像素宽的屏幕中间时，右边就放不下了。
constexpr int kTextWidth = 264;
constexpr int kMargin = 14;
// 和系统设置的窗口的间距。
constexpr int kGap = 12;
// 系统设置移动时没有通知，隔这么久看一次它在哪里。
constexpr auto kFollowInterval = 100ms;
// 这么久还没有打开系统设置，就不再等了。
constexpr auto kOpenTimeout = 10s;

struct Guide {
    QString title;
    QStringList steps;
};

Guide guideTo(Access access)
{
    switch (access) {
    case Access::Screen:
        return {tr("access.screen"), {tr("access.turnOn"), tr("access.reopen")}};
    case Access::KeyPresses:
        return {tr("access.keys"), {tr("access.turnOn"), tr("access.reopen")}};
    case Access::Elements:
        break;
    }
    if (!platform::mustAddForElementAccess())
        return {tr("access.elements"), {tr("access.turnOn")}};
    return {
        tr("access.elements"),
        {tr("access.add"), tr("access.override"), tr("access.acknowledge"), tr("access.allow"), tr("access.password")}};
}

QLabel *createLabel(const QString &text, int fontSize, QFont::Weight weight, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setPixelSize(fontSize);
    font.setWeight(weight);
    label->setFont(font);
    return label;
}

// 宽 width，文字太长时换行。
QLabel *createWrappedLabel(const QString &text, int fontSize, QFont::Weight weight, int width, QWidget *parent)
{
    QLabel *label = createLabel(text, fontSize, weight, parent);
    label->setWordWrap(true);
    label->setFixedSize(width, label->heightForWidth(width));
    return label;
}

class AccessGuide : public QWidget {
public:
    explicit AccessGuide(const Guide &guide);

private:
    // 看一次系统设置的窗口在哪里，移到它旁边。
    void follow();
    QPoint positionBeside(const QRect &settings) const;

    QTimer m_follow;
    // 等系统设置打开。
    QTimer m_wait;
};

AccessGuide::AccessGuide(const Guide &guide)
    : QWidget(nullptr,
              Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint
                  | Qt::WindowDoesNotAcceptFocus)
    , m_wait(this)
{
    setObjectName(QStringLiteral("accessGuide"));
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_ShowWithoutActivating);
    // 半透明的顶层窗口不画样式表背景，外观放在里面的面板上。
    setAttribute(Qt::WA_TranslucentBackground);
    auto *panel = new QWidget(this);
    applyPanelStyle(panel);
    auto *windowLayout = new QVBoxLayout(this);
    windowLayout->setContentsMargins(0, 0, 0, 0);
    windowLayout->setSizeConstraint(QLayout::SetFixedSize);
    windowLayout->addWidget(panel);
    addPopupShadow(this, panel);

    auto *closeAction = new QAction(createIcon(QStringLiteral(":/icons/close.svg")), tr("access.close"), this);
    connect(closeAction, &QAction::triggered, this, &QWidget::close);
    QToolButton *closeButton = createPanelButton(panel);
    closeButton->setDefaultAction(closeAction);
    auto *heading = new QHBoxLayout;
    const int titleWidth = kTextWidth - closeButton->sizeHint().width();
    heading->addWidget(createWrappedLabel(guide.title, 14, QFont::Bold, titleWidth, panel));
    heading->addStretch();
    heading->addWidget(closeButton, 0, Qt::AlignTop);

    auto *steps = new QGridLayout;
    steps->setHorizontalSpacing(8);
    steps->setVerticalSpacing(8);
    for (int number = 1; const QString &step : guide.steps) {
        const int row = steps->rowCount();
        steps->addWidget(createLabel(QString::number(number++), 13, QFont::Bold, panel), row, 0, Qt::AlignTop);
        steps->addWidget(createWrappedLabel(step, 13, QFont::Normal, kTextWidth, panel), row, 1);
    }
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(kMargin, kMargin - panelShape().padding, kMargin, kMargin);
    layout->setSpacing(6);
    layout->addLayout(heading);
    layout->addLayout(steps);

    m_wait.setObjectName(QStringLiteral("accessGuideWait"));
    m_wait.setSingleShot(true);
    connect(&m_wait, &QTimer::timeout, this, &QWidget::close);
    m_wait.start(kOpenTimeout);
    connect(&m_follow, &QTimer::timeout, this, &AccessGuide::follow);
    m_follow.start(kFollowInterval);
}

void AccessGuide::follow()
{
    if (!platform::isSystemSettingsOpen()) {
        // 还在等它打开时，由 m_wait 决定什么时候不再等。
        if (!m_wait.isActive())
            close();
        return;
    }
    m_wait.stop();
    const QRect settings = platform::systemSettingsArea();
    if (settings.isEmpty()) {
        hide();
        return;
    }
    layout()->activate();
    move(positionBeside(settings));
    if (!isVisible()) {
        platform::preparePinnedWindow(this);
        show();
    }
}

QPoint AccessGuide::positionBeside(const QRect &settings) const
{
    const QScreen *screen = QGuiApplication::screenAt(settings.center());
    const QRect area = (screen ? screen : QGuiApplication::primaryScreen())->availableGeometry();
    const int right = settings.right() + 1 + kGap;
    // 两边都放不下时盖住左边的侧栏，要点的都在右边。
    const int x = right + width() <= area.right() + 1 ? right : std::max(settings.x() - kGap - width(), area.x());
    return {x, std::clamp(settings.y(), area.y(), std::max(area.bottom() + 1 - height(), area.y()))};
}

} // namespace

void showAccessGuide(Access access)
{
    static QPointer<AccessGuide> guide;
    delete guide;
    guide = new AccessGuide(guideTo(access));
}

} // namespace stasis::ui
