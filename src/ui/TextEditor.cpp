#include "ui/TextEditor.h"

#include "ui/Colors.h"

#include <QAbstractTextDocumentLayout>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QWheelEvent>

namespace stasis::ui {

namespace {

const QColor kSelectionColor = withOpacity(kAccent, 90 / 255.0);

} // namespace

TextEditor::TextEditor(QWidget *parent)
    : QTextEdit(parent)
    , m_blank(new QTextDocument(this))
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setAutoFillBackground(false);
    setContextMenuPolicy(Qt::NoContextMenu);
    setAcceptRichText(false);
    setCursorWidth(2);
    // 只在 start() 里拿到焦点。滑杆把焦点让给输入框时，这个策略也让点击滑杆不影响正在进行的输入。
    setFocusPolicy(Qt::NoFocus);
    viewport()->setFocusPolicy(Qt::NoFocus);
    hide();
    // 换行的宽度由 place() 决定。控件转过以后，宽度和文字的宽度不同。
    setLineWrapMode(QTextEdit::FixedPixelWidth);
    connect(this, &QTextEdit::textChanged, this, &TextEditor::edited);
    // QTextEdit 只重绘光标和选中的范围没有转过时所在的地方。
    connect(this, &QTextEdit::cursorPositionChanged, viewport(), qOverload<>(&QWidget::update));
    connect(this, &QTextEdit::selectionChanged, viewport(), qOverload<>(&QWidget::update));
}

void TextEditor::start(QTextDocument *document)
{
    const QSignalBlocker blocker(this);
    setDocument(document);
    moveCursor(QTextCursor::End);
    show();
    setFocus();
}

void TextEditor::stop()
{
    const QSignalBlocker blocker(this);
    clearFocus();
    hide();
    // 传空指针会把光标和选中范围的颜色也重置成默认的。
    setDocument(m_blank);
}

void TextEditor::setCaretColor(const QColor &color)
{
    // 光标用文字的颜色画。选中的文字也由别处画，这里只留半透明的底色。
    QPalette palette = this->palette();
    palette.setColor(QPalette::Text, color);
    palette.setColor(QPalette::Highlight, kSelectionColor);
    palette.setColor(QPalette::HighlightedText, Qt::transparent);
    setPalette(palette);
}

void TextEditor::place(const QRect &textRect, const QTransform &toParent)
{
    const QTransform toParentWidget = QTransform::fromTranslate(textRect.x(), textRect.y()) * toParent;
    const QRect area = toParentWidget.mapRect(QRectF(QPointF(), textRect.size())).toAlignedRect();
    m_toWidget = toParentWidget * QTransform::fromTranslate(-area.x(), -area.y());
    setLineWrapColumnOrWidth(textRect.width());
    setGeometry(area);
}

void TextEditor::paintEvent(QPaintEvent *event)
{
    if (m_toWidget.isIdentity()) {
        QTextEdit::paintEvent(event);
        return;
    }
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette = palette();
    const QTextCursor cursor = textCursor();
    // 小于 -1 的值表示光标在还没上屏的文字里，见 QTextLayout。
    context.cursorPosition = m_composingCaret ? -(*m_composingCaret + 2) : cursor.position();
    if (cursor.hasSelection()) {
        QTextCharFormat format;
        format.setBackground(palette().highlight());
        format.setForeground(palette().highlightedText());
        context.selections.append({cursor, format});
    }
    QPainter painter(viewport());
    painter.setTransform(m_toWidget, true);
    document()->documentLayout()->draw(&painter, context);
}

bool TextEditor::viewportEvent(QEvent *event)
{
    const auto *mouse = dynamic_cast<QMouseEvent *>(event);
    if (!mouse || m_toWidget.isIdentity())
        return QTextEdit::viewportEvent(event);
    // QTextEdit 会再加上滚动的距离。
    const QPointF scrolled(horizontalScrollBar()->value(), verticalScrollBar()->value());
    QMouseEvent mapped(mouse->type(), m_toWidget.inverted().map(mouse->position()) - scrolled, mouse->globalPosition(),
                       mouse->button(), mouse->buttons(), mouse->modifiers(), mouse->pointingDevice());
    return QTextEdit::viewportEvent(&mapped);
}

QVariant TextEditor::inputMethodQuery(Qt::InputMethodQuery query) const
{
    const QVariant value = QTextEdit::inputMethodQuery(query);
    if (query != Qt::ImCursorRectangle || m_toWidget.isIdentity())
        return value;
    const QPointF scrolled(horizontalScrollBar()->value(), verticalScrollBar()->value());
    return m_toWidget.mapRect(value.toRectF().translated(scrolled));
}

bool TextEditor::event(QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        const auto *key = static_cast<QKeyEvent *>(event);
        // Esc 也是截图窗口的快捷键，编辑时留给输入框。
        if (key->key() == Qt::Key_Escape) {
            event->accept();
            return true;
        }
        // 没有选中文字时没有东西可复制，⌘C 留给截图窗口，复制截图。
        // 撤销和重做也由截图窗口处理，输入的内容撤销完了接着撤销标注。
        if ((key->matches(QKeySequence::Copy) && !textCursor().hasSelection()) || key->matches(QKeySequence::Undo)
            || key->matches(QKeySequence::Redo)) {
            event->ignore();
            return true;
        }
    }
    return QTextEdit::event(event);
}

void TextEditor::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape)
        emit finishRequested();
    else
        QTextEdit::keyPressEvent(event);
}

void TextEditor::inputMethodEvent(QInputMethodEvent *event)
{
    // 还没上屏的文字也由别处画，这里只画下划线。
    QTextCharFormat underline;
    underline.setForeground(Qt::transparent);
    underline.setUnderlineStyle(QTextCharFormat::SingleUnderline);
    underline.setUnderlineColor(palette().color(QPalette::Text));
    QList<QInputMethodEvent::Attribute> attributes = event->attributes();
    m_composingCaret.reset();
    for (QInputMethodEvent::Attribute &attribute : attributes) {
        if (attribute.type == QInputMethodEvent::TextFormat)
            attribute.value = underline;
        else if (attribute.type == QInputMethodEvent::Cursor && !event->preeditString().isEmpty())
            m_composingCaret = attribute.start;
    }
    QInputMethodEvent changed(event->preeditString(), attributes);
    changed.setCommitString(event->commitString(), event->replacementStart(), event->replacementLength());
    QTextEdit::inputMethodEvent(&changed);
    // 还没上屏的文字变化时 QTextEdit 不发出 textChanged。
    emit edited();
}

void TextEditor::wheelEvent(QWheelEvent *event)
{
    // 交给截图窗口调字号。
    event->ignore();
}

} // namespace stasis::ui
