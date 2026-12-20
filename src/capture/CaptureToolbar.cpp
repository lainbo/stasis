#include "capture/CaptureToolbar.h"

#include <QAction>
#include <QHBoxLayout>
#include <QToolButton>

#include <algorithm>

namespace stasis {

namespace {

constexpr int kGap = 8;

constexpr auto kStyleSheet = R"(
#captureToolbar {
    background: #f5f5f7;
    border: 1px solid rgba(0, 0, 0, 0.18);
    border-radius: 8px;
}
QToolButton {
    border: none;
    border-radius: 6px;
    padding: 4px;
}
QToolButton:hover {
    background: rgba(0, 0, 0, 0.08);
}
QToolButton:pressed {
    background: rgba(0, 0, 0, 0.16);
}
)";

} // namespace

CaptureToolbar::CaptureToolbar(const QList<QAction *> &actions, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("captureToolbar"));
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(QString::fromUtf8(kStyleSheet));
    setCursor(Qt::ArrowCursor);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(2);
    for (QAction *action : actions) {
        auto *button = new QToolButton(this);
        button->setDefaultAction(action);
        button->setIconSize(QSize(20, 20));
        button->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(button);
    }
    adjustSize();
}

void CaptureToolbar::placeNear(const QRect &selection)
{
    const QRect area = parentWidget()->rect();
    const int selectionRight = selection.x() + selection.width();
    const int selectionBottom = selection.y() + selection.height();

    const int x = std::clamp(selectionRight - width(), kGap, area.width() - kGap - width());
    int y = selectionBottom + kGap;
    if (y + height() > area.height()) {
        y = selection.y() - kGap - height();
        if (y < 0)
            y = selectionBottom - kGap - height();
    }
    move(x, y);
}

} // namespace stasis
