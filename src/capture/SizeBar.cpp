#include "capture/SizeBar.h"

#include "capture/PanelLayout.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"
#include "ui/NumberField.h"
#include "ui/Panel.h"

#include <QActionGroup>
#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QRegularExpressionValidator>
#include <QStyle>
#include <QToolButton>

#include <algorithm>

namespace stasis {

namespace {

// %1 是字号，%2 是数字超出范围时的底色。
constexpr auto kStyleSheet = R"(
QLabel, QLineEdit, QToolButton {
    color: white;
    font-size: %1px;
}
QLineEdit, QToolButton {
    background: transparent;
    border: none;
    border-radius: 3px;
}
QLineEdit:hover, QLineEdit:focus, QToolButton:hover {
    background: rgba(255, 255, 255, 0.2);
}
QLineEdit[invalid="true"] {
    background: %2;
}
QToolButton {
    padding: 0 15px 0 3px;
}
QToolButton::menu-indicator {
    image: none;
}
)";
// QLineEdit 自己在数字两边留的空白，加上光标的位置。
constexpr int kFieldPadding = 6;
// 箭头的大小，和它的中心到按钮右边的距离。
constexpr QSizeF kArrowSize(6, 3);
constexpr qreal kArrowInset = 8;

} // namespace

// 输入一边有多少像素。输入时占用全部按键，截图的快捷键不起作用。
class SizeBar::Field : public ui::NumberField {
public:
    // 输入了新的数值时发出 bar 的 entered。
    Field(const QString &name, void (SizeBar::*entered)(int), SizeBar *bar)
        : NumberField(0, bar)
        , m_bar(bar)
        , m_entered(entered)
    {
        setObjectName(name);
        // 超出范围的也要能输入，才能写明最多填多少。9 位数不会超出 int 的范围。
        setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("\\d{0,9}")), this));
        // 右键菜单会被截图窗口盖住。
        setContextMenuPolicy(Qt::NoContextMenu);
        connect(this, &QLineEdit::textEdited, this, [this] { setRefused(false); });
    }

    // 换到别的窗口时没有焦点，回来以后接着输入。
    bool isTyping() const { return window()->focusWidget() == this; }
    int maximum() const { return m_maximum; }
    bool isRefused() const { return property("invalid").toBool(); }

    // 换成新的数值，放弃正在输入的。
    void reset(int value, int maximum)
    {
        m_value = value;
        m_maximum = maximum;
        restore();
    }

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ShortcutOverride) {
            event->accept();
            return true;
        }
        return NumberField::event(event);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape)
            restore();
        // 超出范围时按回车，接着输入。
        if (!ui::endsInput(event) || submit())
            NumberField::keyPressEvent(event);
    }

    // 按了 Tab。
    bool focusNextPrevChild(bool) override
    {
        if (submit()) {
            Field *other = m_bar->otherThan(this);
            other->setFocus(Qt::TabFocusReason);
            other->selectAll();
        }
        return true;
    }

    // 点工具栏或者画面时焦点不会离开，要自己结束输入。
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() != QEvent::MouseButtonPress || !object->isWidgetType() || object == this)
            return false;
        // 点另一块屏幕时，这个窗口先失去了焦点，clearFocus() 不会再调用 focusOutEvent()。
        endTyping();
        clearFocus();
        // 点在画面上只是结束输入，不改变选区。
        return static_cast<QWidget *>(object)->isWindow();
    }

    void focusInEvent(QFocusEvent *event) override
    {
        NumberField::focusInEvent(event);
        qApp->installEventFilter(this);
        emit m_bar->typingStarted();
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        // NumberField 会换回原来的数值，超出范围的数字就不见了。
        QLineEdit::focusOutEvent(event);
        if (event->reason() != Qt::ActiveWindowFocusReason)
            endTyping();
    }

    void hideEvent(QHideEvent *event) override
    {
        endTyping();
        NumberField::hideEvent(event);
    }

    void showEvent(QShowEvent *event) override
    {
        NumberField::showEvent(event);
        restore();
    }

private:
    void endTyping()
    {
        qApp->removeEventFilter(this);
        // 收起时放弃输入，再显示时换回实际的数值。
        if (isVisible())
            submit();
    }

    // 让输入的数字生效，删空了算放弃。超出范围时返回 false，数字留着。
    bool submit()
    {
        const int number = text().toInt();
        if (!text().isEmpty() && number != m_value) {
            if (number < 1 || number > m_maximum) {
                setRefused(true);
                return false;
            }
            emit(m_bar->*m_entered)(number);
        }
        restore();
        return true;
    }

    void restore()
    {
        setText(QString::number(m_value));
        setRefused(false);
    }

    void setRefused(bool refused)
    {
        setProperty("invalid", refused);
        // 样式表里的属性选择器要重新应用样式才生效。
        style()->unpolish(this);
        style()->polish(this);
        // 和内容一样宽，输入时至少放得下原来的数字。
        const auto widthOf = [this](const QString &number) { return fontMetrics().horizontalAdvance(number); };
        setFixedWidth(std::max(widthOf(text()), widthOf(QString::number(m_value))) + kFieldPadding);
        m_bar->showHint(this);
    }

    SizeBar *m_bar;
    void (SizeBar::*m_entered)(int);
    int m_value = 0;
    int m_maximum = 0;
};

// 写着现在的宽高比，右边有一个向下的箭头。createIcon() 的图标在浅色外观下是深色的，在这里看不清，所以自己画。
class SizeBar::RatioButton : public QToolButton {
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QToolButton::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::white, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QRectF arrow(QPointF(), kArrowSize);
        arrow.moveCenter({width() - kArrowInset, height() / 2.0 + 0.5});
        painter.drawPolyline(QPolygonF{arrow.topLeft(), QPointF(arrow.center().x(), arrow.bottom()), arrow.topRight()});
    }
};

SizeBar::SizeBar(const QActionGroup *ratios, QWidget *parent)
    : QWidget(parent)
    , m_width(new Field(QStringLiteral("selectionWidth"), &SizeBar::widthEntered, this))
    , m_height(new Field(QStringLiteral("selectionHeight"), &SizeBar::heightEntered, this))
    , m_hint(new QLabel(this))
{
    setObjectName(QStringLiteral("selectionSize"));
    setCursor(Qt::ArrowCursor);
    setStyleSheet(QString::fromUtf8(kStyleSheet).arg(kLabelFontSize).arg(ui::kPrimaryColor.name()));
    m_hint->setObjectName(QStringLiteral("selectionHint"));

    auto *ratio = new RatioButton(this);
    ratio->setObjectName(QStringLiteral("selectionRatio"));
    ratio->setFocusPolicy(Qt::NoFocus);
    ratio->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(ratio);
    ui::applyPanelMenuStyle(menu);
    ui::placeMenuBelowPanel(menu);
    connect(menu, &QMenu::aboutToShow, menu, [menu] { platform::preparePopupWindow(menu); });
    menu->addActions(ratios->actions());
    ratio->setMenu(menu);
    ratio->setText(ratios->checkedAction()->text());
    for (const QAction *action : ratios->actions()) {
        connect(action, &QAction::toggled, this, [this, ratio, action](bool checked) {
            if (!checked)
                return;
            ratio->setText(action->text());
            fit();
        });
    }

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(kLabelPadding.width() - 2, kLabelPadding.height(), kLabelPadding.width() - 2,
                               kLabelPadding.height());
    layout->setSpacing(2);
    layout->addWidget(m_width);
    layout->addWidget(new QLabel(QStringLiteral("×"), this));
    layout->addWidget(m_height);
    layout->addWidget(ratio);
    m_hint->setContentsMargins(4, 0, 2, 0);
    layout->addWidget(m_hint);

    // 输入框、标签和按钮把文字放在正中时，取整的方法不同。高度比文字多 2 时结果一样，看起来是一行字。
    m_width->ensurePolished();
    const int height = qRound(QFontMetricsF(m_width->font()).height()) + 2;
    for (QWidget *part : findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
        part->setFixedHeight(height);
}

void SizeBar::setSizes(const QSize &size, const QSize &maximum)
{
    if (size == m_size && maximum == m_maximum)
        return;
    m_size = size;
    m_maximum = maximum;
    m_width->reset(size.width(), maximum.width());
    m_height->reset(size.height(), maximum.height());
}

bool SizeBar::isTyping() const
{
    return m_width->isTyping() || m_height->isTyping();
}

void SizeBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kLabelBackground);
    painter.drawRoundedRect(rect(), kLabelRadius, kLabelRadius);
}

SizeBar::Field *SizeBar::otherThan(const Field *field) const
{
    return field == m_width ? m_height : m_width;
}

void SizeBar::showHint(const Field *latest)
{
    const Field *refused = latest->isRefused() ? latest : otherThan(latest);
    m_hint->setText(tr("selection.sizeLimit").arg(refused->maximum()));
    m_hint->setVisible(refused->isRefused());
    fit();
}

void SizeBar::fit()
{
    adjustSize();
    emit resized();
}

} // namespace stasis
