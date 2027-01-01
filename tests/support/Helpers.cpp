#include "support/Fixture.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QProcess>
#include <QWheelEvent>

#include <algorithm>

QString nativeKeys(QString text)
{
#ifdef Q_OS_WIN
    for (const auto &[mac, windows] :
         {std::pair("Cmd、Ctrl 或 Opt", "Ctrl 或 Alt"), std::pair("Ctrl+Cmd+", "Win+Ctrl+"), std::pair("Cmd+", "Ctrl+"),
          std::pair("Opt+", "Alt+"), std::pair("Delete", "Backspace")})
        text.replace(mac, windows);
#endif
    return text;
}

void setWritable(const QString &directory, bool writable)
{
#ifdef Q_OS_WIN
    // Windows 的只读属性对文件夹不起作用，要在权限里禁止所有人（S-1-1-0）新建文件和文件夹。
    QProcess process;
    process.start("icacls",
                  QStringList{QDir::toNativeSeparators(directory)}
                      + (writable ? QStringList{"/remove:d", "*S-1-1-0"} : QStringList{"/deny", "*S-1-1-0:(WD,AD)"}));
    QVERIFY(process.waitForFinished());
    QCOMPARE(process.exitCode(), 0);
#else
    const QFile::Permissions readable = QFile::ReadOwner | QFile::ExeOwner;
    QVERIFY(QFile::setPermissions(directory, writable ? readable | QFile::WriteOwner : readable));
#endif
}

void drag(QWidget *widget, const QPoint &from, const QPoint &to, Qt::KeyboardModifiers modifiers)
{
    QTest::mousePress(widget, Qt::LeftButton, modifiers, from);
    // QTest::mouseMove() 不能带修饰键。
    for (const QPoint &pos : {(from + to) / 2, to})
        QTest::mouseEvent(QTest::MouseMove, widget, Qt::NoButton, modifiers, pos);
    QTest::mouseRelease(widget, Qt::LeftButton, modifiers, to);
}

void dragBy(QWidget *widget, const QPoint &offset, Qt::MouseButton button)
{
    const QPoint start = widget->mapToGlobal(widget->rect().center());
    QTest::mousePress(widget, button, {}, widget->mapFromGlobal(start));
    for (const QPoint &pos : {start + offset / 2, start + offset})
        QTest::mouseMove(widget, widget->mapFromGlobal(pos));
    QTest::mouseRelease(widget, button, {}, widget->mapFromGlobal(start + offset));
}

void hover(QWidget *widget, const QPoint &pos)
{
    QMouseEvent event(QEvent::MouseMove, pos, widget->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
}

QPoint belowPanel(const QWidget *panel)
{
    return {panel->geometry().center().x(), panel->geometry().bottom() + 6};
}

int shadowAt(CaptureOverlay *overlay, const QPoint &pos)
{
    const QImage image = overlay->grab().toImage();
    return qGray(image.pixel(2, 2)) - qGray(image.pixel(pos));
}

void doubleClick(QWidget *widget, const QPoint &pos)
{
    QTest::mouseClick(widget, Qt::LeftButton, {}, pos);
    QTest::mouseDClick(widget, Qt::LeftButton, {}, pos);
    QTest::mouseRelease(widget, Qt::LeftButton, {}, pos);
}

bool isShape(Tool tool)
{
    return tool == Tool::Rectangle || tool == Tool::Ellipse || tool == Tool::Spotlight || tool == Tool::Mosaic;
}

bool isPlacedByClick(Tool tool)
{
    return tool == Tool::Text || tool == Tool::Number;
}

bool hasWidth(const ToolSpec &spec)
{
    return std::ranges::any_of(spec.variants, &ToolVariant::hasWidth);
}

QImage onDisplay(const QWidget *window)
{
    return window->screen()->grabWindow(window->winId()).toImage();
}

void turnWheel(QWidget *widget, const QPoint &pos, int steps, Qt::KeyboardModifiers modifiers)
{
    QTest::wheelEvent(widget->windowHandle(), pos, {0, steps * QWheelEvent::DefaultDeltasPerStep}, {}, modifiers);
}

QString fileName(const QFileDialog *dialog)
{
    return dialog->findChild<QLineEdit *>("fileNameEdit")->text();
}

std::function<void(QDialog *)> answerMessage(const QString &choice, QString *shown)
{
    return [choice, shown](QDialog *dialog) {
        auto *box = qobject_cast<QMessageBox *>(dialog);
        *shown = box->text() + '\n' + box->informativeText();
        for (QAbstractButton *button : box->buttons()) {
            if (button->text() == choice)
                return button->click();
        }
        box->reject();
        QFAIL(qPrintable("提示框里没有：" + choice));
    };
}
