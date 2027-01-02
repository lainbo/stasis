#include "settings/ToolbarPage.h"

#include "capture/ToolbarLayout.h"
#include "settings/Icon.h"
#include "settings/PageLayout.h"
#include "ui/Colors.h"
#include "ui/Style.h"

#include <QAbstractButton>
#include <QApplication>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace stasis::settings {

namespace {

constexpr int kCellHeight = 32;
constexpr qreal kCellRadius = 6;
constexpr int kCellSpacing = 4;
// 图标和按钮的边之间的空隙。
constexpr int kCellPadding = 6;
constexpr int kSeparatorWidth = 14;
constexpr int kSeparatorHeight = 18;
constexpr int kAreaPadding = 8;
// 标出松开以后放在哪里的竖线。
constexpr int kMarkerWidth = 2;

} // namespace

// 一个按钮或者一条分隔线。点一下，或者拖到别处。
class ToolbarPage::Cell : public QAbstractButton {
public:
    // showsName 为 false 时只显示图标，名称写在提示里。
    Cell(const ToolbarButton &button, bool showsName, QWidget *parent)
        : QAbstractButton(parent)
        , m_showsName(showsName)
    {
        setText(button.name);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
        if (!button.icon.isEmpty())
            setIcon(QIcon(button.icon));
        if (showsName) {
            setFixedSize(3 * kCellPadding + kIconSize.width() + fontMetrics().horizontalAdvance(button.name),
                         kCellHeight);
        } else {
            setToolTip(button.name);
            setFixedSize(button.icon.isEmpty() ? kSeparatorWidth : kCellHeight, kCellHeight);
        }
    }

    // 拖动时，和拖完松开时调用，参数是鼠标在屏幕上的位置。
    std::function<void(QPoint)> onDragged;
    std::function<void(QPoint)> onDropped;

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QColor color = palette().color(QPalette::WindowText);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        if (m_isDragging) {
            painter.setOpacity(0.3);
        } else if (underMouse()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(ui::withOpacity(color, 0.08));
            painter.drawRoundedRect(rect(), kCellRadius, kCellRadius);
        }
        const QRect picture(0, 0, m_showsName ? 2 * kCellPadding + kIconSize.width() : width(), height());
        if (icon().isNull()) {
            painter.fillRect(QRect(picture.width() / 2, (height() - kSeparatorHeight) / 2, 1, kSeparatorHeight),
                             ui::withOpacity(color, 0.4));
        } else {
            drawIcon(&painter, {kCellPadding, (height() - kIconSize.height()) / 2}, icon(), color);
        }
        if (m_showsName) {
            painter.setPen(color);
            painter.drawText(rect().adjusted(picture.width(), 0, 0, 0), Qt::AlignVCenter, text());
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        m_pressPos = event->position().toPoint();
        QAbstractButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!event->buttons().testFlag(Qt::LeftButton))
            return;
        const int moved = (event->position().toPoint() - m_pressPos).manhattanLength();
        if (!m_isDragging && moved < QApplication::startDragDistance())
            return;
        onDragged(event->globalPosition().toPoint());
        m_isDragging = true;
        // 松开时不算点击。
        setDown(false);
        update();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QAbstractButton::mouseReleaseEvent(event);
        if (event->button() == Qt::LeftButton && std::exchange(m_isDragging, false))
            onDropped(event->globalPosition().toPoint());
    }

private:
    bool m_showsName;
    bool m_isDragging = false;
    QPoint m_pressPos;
};

// 放按钮的底板。按钮从左到右排列，放不下时换行。
class ToolbarPage::Area : public QWidget {
public:
    // 松开鼠标时会放在第 index 个按钮前面，line 是标出这个位置的竖线。
    struct Gap {
        qsizetype index;
        QRect line;
    };

    Area(const QString &name, QWidget *parent)
        : QWidget(parent)
    {
        setObjectName(name);
    }

    void setCells(const QList<Cell *> &cells)
    {
        for (Cell *cell : std::exchange(m_cells, cells)) {
            cell->hide();
            // 现在可能正在处理它的点击。
            cell->deleteLater();
        }
        for (Cell *cell : m_cells)
            cell->show();
        arrange(width(), true);
        updateGeometry();
    }

    // 布局先按宽度算好高度，窗口变宽或变窄时，下面的内容才会和底板同时移动。
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange(width, false); }

    // pos 是屏幕上的位置，不在这块底板上时为空。
    std::optional<Gap> gapAt(const QPoint &pos) const
    {
        const QPoint inside = mapFromGlobal(pos);
        if (!rect().contains(inside))
            return {};
        // 底板的边上算作离它最近的一行。
        const int y = std::clamp(inside.y(), kAreaPadding, height() - kAreaPadding - 1);
        const auto isInRow = [y](const Cell *cell) {
            return y >= cell->y() && y < cell->y() + kCellHeight + kCellSpacing;
        };
        const auto next = std::ranges::find_if(m_cells, [&](const Cell *cell) {
            return y < cell->y() || (isInRow(cell) && inside.x() < cell->geometry().center().x());
        });
        const auto index = next - m_cells.begin();
        // 在一行的最后面时，竖线画在前一个的右边，不画到下一行。
        const QRect line = index > 0 && isInRow(m_cells[index - 1])
            ? m_cells[index - 1]->geometry().translated(m_cells[index - 1]->width(), 0)
            : (*next)->geometry().translated(-kCellSpacing, 0);
        return Gap{index, {line.x() + (kCellSpacing - kMarkerWidth) / 2, line.y(), kMarkerWidth, line.height()}};
    }

    // 画出 gap 的竖线，为空时不画。
    void showGap(const std::optional<Gap> &gap)
    {
        m_marker = gap ? gap->line : QRect();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        ui::drawCard(&painter, rect(), palette());
        painter.fillRect(m_marker, palette().color(QPalette::Accent));
    }

    void resizeEvent(QResizeEvent *) override { arrange(width(), true); }

private:
    // 返回底板宽 width 时要多高，moves 为 true 时把按钮放到各自的位置。
    int arrange(int width, bool moves) const
    {
        QPoint pos(kAreaPadding, kAreaPadding);
        for (Cell *cell : m_cells) {
            if (pos.x() + cell->width() > width - kAreaPadding)
                pos = {kAreaPadding, pos.y() + kCellHeight + kCellSpacing};
            if (moves)
                cell->move(pos);
            pos.rx() += cell->width() + kCellSpacing;
        }
        return pos.y() + kCellHeight + kAreaPadding;
    }

    QList<Cell *> m_cells;
    QRect m_marker;
};

ToolbarPage::ToolbarPage()
    : m_restoreButton(createButton(tr("settings.restoreDefaults"), this))
    , m_dragged(new QLabel(this))
{
    m_restoreButton->setObjectName("restoreToolbar");
    connect(m_restoreButton, &QPushButton::clicked, this, [this] { changeItems(defaultToolbar()); });
    createHeader(this, tr("settings.toolbar.title"), m_restoreButton, tr("settings.toolbar.hint"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);

    m_toolbar = new Area(QStringLiteral("toolbarButtons"), content->widget());
    m_problem = createProblem(content->widget());
    m_problem->setText(tr("settings.toolbar.required"));
    m_available = new Area(QStringLiteral("availableButtons"), content->widget());
    QVBoxLayout *layout = content->contentLayout();
    addGroup(layout, tr("settings.toolbar.shown"), tr("settings.toolbar.shown.hint"));
    layout->addWidget(m_toolbar);
    layout->addWidget(m_problem);
    addGroup(layout, tr("settings.toolbar.available"), tr("settings.toolbar.available.hint"));
    layout->addWidget(m_available);
    layout->addStretch();

    m_dragged->setObjectName("draggedButton");
    m_dragged->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dragged->hide();
    m_dragged->raise();
    showItems(savedToolbar());
}

void ToolbarPage::changeItems(const QStringList &items)
{
    saveToolbar(items);
    showItems(items);
}

void ToolbarPage::showItems(const QStringList &items)
{
    m_items = items;
    m_restoreButton->setEnabled(items != defaultToolbar());
    m_problem->hide();

    const ToolbarButton separator{.id = kToolbarSeparator, .name = tr("settings.toolbar.separator"), .icon = {}};
    // 分隔线可以加很多条，所以一直在下面。
    QList<Cell *> available{createCell(separator, {})};
    QList<Cell *> shown(items.size());
    for (qsizetype i = 0; i < items.size(); ++i) {
        if (items[i] == kToolbarSeparator)
            shown[i] = createCell(separator, i);
    }
    for (const ToolbarButton &button : toolbarButtons()) {
        if (const qsizetype index = items.indexOf(button.id); index >= 0)
            shown[index] = createCell(button, index);
        else
            available.append(createCell(button, {}));
    }
    m_toolbar->setCells(shown);
    m_available->setCells(available);
}

ToolbarPage::Cell *ToolbarPage::createCell(const ToolbarButton &button, std::optional<qsizetype> index)
{
    auto *cell = new Cell(button, !index, index ? m_toolbar : m_available);
    connect(cell, &QAbstractButton::clicked, this,
            [this, button, index] { moveItem(button, index, index ? std::nullopt : std::optional(m_items.size())); });
    cell->onDragged = [this, cell](const QPoint &pos) {
        if (!m_dragged->isVisible()) {
            // 底色透明，下面标出位置的竖线才看得到。
            QPixmap picture(cell->size() * cell->devicePixelRatio());
            picture.setDevicePixelRatio(cell->devicePixelRatio());
            picture.fill(Qt::transparent);
            cell->render(&picture, {}, {}, QWidget::DrawChildren);
            m_dragged->setPixmap(picture);
            m_dragged->adjustSize();
            m_dragged->show();
        }
        m_dragged->move(mapFromGlobal(pos) - m_dragged->rect().center());
        m_toolbar->showGap(m_toolbar->gapAt(pos));
    };
    cell->onDropped = [this, button, index](const QPoint &pos) {
        m_dragged->hide();
        m_toolbar->showGap({});
        const std::optional<Area::Gap> gap = m_toolbar->gapAt(pos);
        moveItem(button, index, gap ? std::optional(gap->index) : std::nullopt);
    };
    return cell;
}

void ToolbarPage::moveItem(const ToolbarButton &button, std::optional<qsizetype> from, std::optional<qsizetype> to)
{
    if (button.isRequired && !to) {
        m_problem->show();
        return;
    }
    QStringList items = m_items;
    if (to)
        items.insert(*to, button.id);
    if (from)
        items.removeAt(to && *to <= *from ? *from + 1 : *from);
    changeItems(items);
}

} // namespace stasis::settings
