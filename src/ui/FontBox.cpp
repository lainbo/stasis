#include "ui/FontBox.h"

#include "platform/FontNames.h"
#include "ui/Colors.h"
#include "ui/Icon.h"
#include "ui/Motion.h"
#include "ui/NumberField.h"
#include "ui/Panel.h"

#include <QAction>
#include <QApplication>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QListWidget>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QWheelEvent>

#include <algorithm>
#include <limits>
#include <utility>

namespace stasis::ui {

namespace {

constexpr int kWidth = 150;
constexpr int kListWidth = 270;
constexpr int kVisibleItems = 8;
// 列表和面板的间距。
constexpr int kListGap = 4;
// 列表里中文名和英文名的间距，以及英文名和右边的距离。
constexpr int kNameGap = 12;
constexpr int kNameMargin = 6;
// matchRank() 的结果，表示不匹配。
constexpr int kNoMatch = std::numeric_limits<int>::max();

// name 和 query 有多接近，越小越接近。
// 连在一起出现的最接近，依次是在开头、在单词开头、在单词中间。只是按顺序出现的，中间断开的次数越少越接近。
int matchRank(const QString &name, const QString &query)
{
    if (const qsizetype at = name.indexOf(query, 0, Qt::CaseInsensitive); at >= 0) {
        if (at == 0)
            return 0;
        return name[at - 1].isLetterOrNumber() ? 2 : 1;
    }
    int breaks = 0;
    qsizetype next = 0;
    for (const QChar character : query) {
        if (character.isSpace())
            continue;
        const qsizetype at = name.indexOf(character, next, Qt::CaseInsensitive);
        if (at < 0)
            return kNoMatch;
        breaks += at != next;
        next = at + 1;
    }
    return 3 + breaks;
}

bool isListKey(int key)
{
    return key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown;
}

// 显示中文名的字体，在同一行的右边用灰色写出英文名。
class FontDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        const QString name = index.data().toString();
        const QString family = index.data(Qt::UserRole).toString();
        if (family == name)
            return;
        const int left = option.fontMetrics.horizontalAdvance(name) + kNameGap;
        const QRect area = option.rect.adjusted(left, 0, -kNameMargin, 0);
        painter->setPen(withOpacity(panelColors().text, 0.43));
        painter->drawText(area, Qt::AlignRight | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(family, Qt::ElideRight, area.width()));
    }
};

} // namespace

class FontBox::List : public QListWidget {
public:
    using QListWidget::QListWidget;

protected:
    void wheelEvent(QWheelEvent *event) override
    {
        QListWidget::wheelEvent(event);
        // 滚动到头以后也不传给截图窗口，否则会改字号。
        event->accept();
    }
};

FontBox::FontBox(QWidget *parent)
    : QLineEdit(parent)
    , m_list(new List(parent->window()))
{
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(kWidth);
    const QAction *arrow = addAction(createIcon(QStringLiteral(":/icons/chevron-down.svg")), TrailingPosition);
    connect(arrow, &QAction::triggered, this, [this] {
        if (m_list->isVisible())
            close();
        else
            open();
    });
    connect(this, &QLineEdit::textEdited, this, [this](const QString &query) {
        stopSlidePanel(window(), PanelLayer::Tertiary);
        showMatches(query);
    });

    applyPanelStyle(m_list);
    m_list->setCursor(Qt::ArrowCursor);
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setUniformItemSizes(true);
    m_list->setItemDelegate(new FontDelegate(m_list));
    m_list->hide();
    connect(m_list, &QListWidget::itemClicked, this, &FontBox::chooseCurrent);
}

QString FontBox::shownName(const QString &family)
{
    if (family.isEmpty())
        return tr("options.font.default");
    const QString name = platform::localizedFontFamily(family);
    const bool chinese =
        std::ranges::any_of(name, [](QChar character) { return character.script() == QChar::Script_Han; });
    return chinese ? name : family;
}

void FontBox::setFamily(const QString &family)
{
    m_family = family;
    // 正在输入时不改写。
    if (m_list->isVisible())
        return;
    setText(shownName(family));
    // 名字太长时显示开头。
    setCursorPosition(0);
}

void FontBox::open()
{
    m_previousFocus = window()->focusWidget();
    m_fonts = {{QString(), shownName({})}};
    for (const QString &family : QFontDatabase::families()) {
        // 私有字体是系统界面自己用的。
        if (!QFontDatabase::isPrivateFamily(family))
            m_fonts.append({family, shownName(family)});
    }
    // 先让其他三级菜单（如描边菜单）向左淡出，再由本列表衔接为两段式滑入。
    emit opened();
    // 显示出来以后才能量出每一行和边框的高度。
    m_list->show();
    showMatches({});
    m_list->setCurrentRow(int(std::ranges::find(m_fonts, m_family, &Font::family) - m_fonts.begin()));
    m_list->scrollToItem(m_list->currentItem(), QAbstractItemView::PositionAtCenter);
    slidePanel(window(), PanelLayer::Tertiary, {}, m_list);
    setFocus();
    selectAll();
    // 色块、按钮这些控件点了不拿走焦点，只能从鼠标事件得知点了别处。
    qApp->installEventFilter(this);
}

void FontBox::close()
{
    if (m_list->isHidden())
        return;
    qApp->removeEventFilter(this);
    slidePanelOut(m_list, PanelLayer::Tertiary);
    setFamily(m_family);
    if (m_previousFocus)
        m_previousFocus->setFocus();
    else
        clearFocus();
}

void FontBox::showMatches(const QString &query)
{
    QList<std::pair<int, Font>> matches;
    for (const Font &font : std::as_const(m_fonts)) {
        const int rank = std::min(matchRank(font.name, query), matchRank(font.family, query));
        if (rank != kNoMatch)
            matches.emplaceBack(rank, font);
    }
    std::ranges::stable_sort(matches, {}, &std::pair<int, Font>::first);

    m_list->clear();
    for (const auto &[rank, font] : std::as_const(matches)) {
        auto *item = new QListWidgetItem(font.name, m_list);
        item->setData(Qt::UserRole, font.family);
    }
    if (matches.isEmpty()) {
        m_list->addItem(tr("options.font.none"));
        m_list->item(0)->setFlags(Qt::NoItemFlags);
    } else {
        m_list->setCurrentRow(0);
    }

    const int rows = std::min(m_list->count(), kVisibleItems);
    m_list->resize(kListWidth, rows * m_list->visualItemRect(m_list->item(0)).height() + m_list->frameWidth() * 2);
    const QWidget *panel = parentWidget();
    int y = panel->y() + panel->height() + kListGap;
    if (y + m_list->height() > window()->height())
        y = panel->y() - kListGap - m_list->height();
    m_list->move(mapTo(window(), QPoint()).x(), y);
}

void FontBox::chooseCurrent()
{
    const QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    const QString family = item->data(Qt::UserRole).toString();
    close();
    emit familyChosen(family);
}

bool FontBox::event(QEvent *event)
{
    // 回车和 Esc 也是截图窗口的快捷键，输入时留给输入框。
    if (event->type() == QEvent::ShortcutOverride && endsInput(event)) {
        event->accept();
        return true;
    }
    return QLineEdit::event(event);
}

bool FontBox::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        const auto *widget = qobject_cast<QWidget *>(object);
        if (widget && widget != this && !isAncestorOf(widget) && widget != m_list && !m_list->isAncestorOf(widget))
            close();
    }
    return QLineEdit::eventFilter(object, event);
}

void FontBox::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape)
        close();
    else if (endsInput(event))
        chooseCurrent();
    else if (isListKey(event->key()))
        QCoreApplication::sendEvent(m_list, event);
    else
        QLineEdit::keyPressEvent(event);
}

void FontBox::mousePressEvent(QMouseEvent *event)
{
    m_starting = m_list->isHidden();
    if (m_starting)
        open();
    QLineEdit::mousePressEvent(event);
}

void FontBox::mouseReleaseEvent(QMouseEvent *event)
{
    QLineEdit::mouseReleaseEvent(event);
    // 第一次点击选中原来的名字，直接输入就能替换。
    if (std::exchange(m_starting, false))
        selectAll();
}

void FontBox::focusOutEvent(QFocusEvent *event)
{
    QLineEdit::focusOutEvent(event);
    close();
}

void FontBox::hideEvent(QHideEvent *event)
{
    QLineEdit::hideEvent(event);
    close();
}

} // namespace stasis::ui
