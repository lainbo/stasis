#include "support/Fixture.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QImageReader>
#include <QLineEdit>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>

namespace {

// 保存对话框里选格式的框。
QComboBox *fileTypes(const QFileDialog *dialog)
{
    return dialog->findChild<QComboBox *>("fileTypeCombo");
}

} // namespace

// 提取文字、复制和保存。
class OutputTest : public Fixture {
    Q_OBJECT

private slots:
    void textCanBeCopied();
    void textAtEdgesCanBeCopied_data();
    void textAtEdgesCanBeCopied();
    void longCaptureTextCanBeCopied();
    void wideCaptureTextCanBeCopied();
    void blankTextCopyIsReported();
    void failedTextCopyIsReported();
    void copyAndSave();
    void saveCanBeCanceled();
    void failedSaveCanBeRetried();
    void imageCanBeSavedInEachFormat_data();
    void imageCanBeSavedInEachFormat();
    void savedJpgHasUsualSuffix();
    void defaultImageFormatCanBeChosen();
    void tooLongImageIsSavedInAnotherFormat_data();
    void tooLongImageIsSavedInAnotherFormat();
};

void OutputTest::textCanBeCopied()
{
    // 同一行里隔得远的文字用空格隔开。选区外面的文字不识别。
    openWithSelection(textFrame({
        {{120, 120}, "截图工具支持中文和 English 混排，版本 0.1.0"},
        {{120, 160}, "if (x != 0 && y >= 1) return 'ok';"},
        {{120, 200}, "名称"},
        {{400, 200}, "价格"},
        {{120, 300}, "这一行打了码"},
        {{120, 500}, "选区外面"},
    }));
    // 打码的文字不能被识别出来。
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {110, 280}, {300, 310});
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(toolbar(), "OCR 提取文字");
    // 识别需要时间，不让用户等：截图界面马上消失，前台交还给原来的程序。
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(previousAppRestored);
    QCOMPARE(finished.count(), 0);
    QVERIFY(finished.wait());
    QCOMPARE(QGuiApplication::clipboard()->text(),
             "截图工具支持中文和 English 混排，版本 0.1.0\nif (x != 0 && y >= 1) return 'ok';\n名称 价格");
}

void OutputTest::textAtEdgesCanBeCopied_data()
{
    QTest::addColumn<QColor>("background");
    QTest::addColumn<QColor>("color");
    QTest::newRow("浅色") << QColor(Qt::white) << QColor(Qt::black);
    QTest::newRow("深色") << QColor(30, 30, 30) << QColor(Qt::white);
}

// 单击选中界面元素时，选区紧贴着文字。
void OutputTest::textAtEdgesCanBeCopied()
{
    QFETCH(QColor, background);
    QFETCH(QColor, color);
    platform::ScreenFrame frame = plainFrame();
    frame.image.fill(background);
    QFont font(kInterfaceFont);
    font.setPixelSize(14);
    const QPoint baseline(300, 200);
    QPainter painter(&frame.image);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(baseline, "7");
    painter.end();
    open({frame});
    const QRect text = QFontMetrics(font).tightBoundingRect("7").translated(baseline);
    drag(m_overlay, text.topLeft(), text.topLeft() + QPoint(text.width(), text.height()));
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    // 没有识别到时会弹出警告，关掉它才能继续。
    QTimer::singleShot(1000, m_session.get(), [] {
        if (QWidget *warning = QApplication::activeModalWidget())
            warning->close();
    });
    clickButton(toolbar(), "OCR 提取文字");
    QVERIFY(finished.wait());
    QCOMPARE(QGuiApplication::clipboard()->text(), "7");
}

// 滚动时直接点按钮，识别整张长图。长图分段检测，切口上的文字不能漏掉或重复。
void OutputTest::longCaptureTextCanBeCopied()
{
    ScrollingPage page({1360, 4000});
    page.page.fill(Qt::white);
    QPainter painter(&page.page);
    QFont font(kInterfaceFont);
    font.setPixelSize(28);
    painter.setFont(font);
    QStringList expected;
    for (int y = 140; y < 3600; y += 36) {
        expected.append(QString("%1 Downloads 里的照片已经整理好").arg(expected.size() + 100));
        painter.drawText(120, y, expected.last());
    }
    painter.end();
    startLongCapture(page);
    page.scrollTo({0, 3000});
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(scrollToolbar(), "OCR 提取文字");
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeStream::current);
    QVERIFY(finished.wait(20000));
    QCOMPARE(QGuiApplication::clipboard()->text().remove(' '), expected.join('\n').remove(' '));
}

// 横向的长图左右也分段检测，切口上的文字同样不能漏掉或重复。
void OutputTest::wideCaptureTextCanBeCopied()
{
    ScrollingPage page({6000, 1080});
    page.page.fill(Qt::white);
    QPainter painter(&page.page);
    QFont font(kInterfaceFont);
    font.setPixelSize(28);
    painter.setFont(font);
    QStringList expected;
    for (int y = 140; y < 640; y += 50) {
        // 一行字连着，从最左边一直到最右边，每一行的切口落在不同的字上。
        QString line = QString::number(expected.size() + 100);
        while (painter.fontMetrics().horizontalAdvance(line) < 5000)
            line += QString("照片%1已经整理好").arg(line.size() * 7 % 90 + 10);
        expected.append(line);
        painter.drawText(120, y, line);
    }
    painter.end();
    startLongCapture(page);
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo({4600, 0});
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(scrollToolbar(), "OCR 提取文字");
    QVERIFY(finished.wait(20000));
    QCOMPARE(QGuiApplication::clipboard()->text().remove(' '), expected.join('\n'));
}

void OutputTest::blankTextCopyIsReported()
{
    QGuiApplication::clipboard()->setText("原来的内容");
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(toolbar(), "OCR 提取文字");
    appActivated = false;
    previousAppRestored = false;
    const auto warning = [] { return qobject_cast<QMessageBox *>(QApplication::activeModalWidget()); };
    QString title;
    bool inFront = false;
    QTimer timer;
    connect(&timer, &QTimer::timeout, this, [&] {
        if (!warning())
            return;
        title = warning()->text();
        // 本程序要先到前台，否则警告可能被别的窗口挡住。
        inFront = appActivated && !previousAppRestored;
        warning()->close();
    });
    timer.start(10);
    QVERIFY(finished.wait());
    QCOMPARE(title, "没有识别到文字");
    QVERIFY(inFront);
    QVERIFY(previousAppRestored);
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");
}

// 识别到一半出错时告诉用户，之后还能继续截图。
void OutputTest::failedTextCopyIsReported()
{
    QGuiApplication::clipboard()->setText("原来的内容");
    QString warning;
    answerDialogs({[&](QDialog *dialog) {
        warning = qobject_cast<QMessageBox *>(dialog)->text();
        dialog->close();
    }});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    memoryFull = true;
    clickButton(toolbar(), "OCR 提取文字");
    QVERIFY(finished.wait());
    memoryFull = false;
    QCOMPARE(warning, "没能识别文字");
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");
}

void OutputTest::copyAndSave()
{
    const QImage image = exported();
    QSignalSpy copied(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(copied.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);

    openWithSelection();
    QTemporaryDir directory;
    const QString path = directory.filePath("截图.png");
    bool overlayHidden = false;
    saveWith([&](QFileDialog *dialog) {
        overlayHidden = !m_overlay->isVisible();
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QVERIFY(overlayHidden);
    QImage saved = QImage(path).convertToFormat(image.format());
    saved.setDevicePixelRatio(kScale);
    QCOMPARE(saved, image);
    QCOMPARE(saved.colorSpace(), image.colorSpace());
    QCOMPARE(saved.dotsPerMeterX(), image.dotsPerMeterX());
}

void OutputTest::saveCanBeCanceled()
{
    QSignalSpy canceled(m_session.get(), &CaptureSession::finished);
    saveWith([](QFileDialog *dialog) { dialog->reject(); });
    QCOMPARE(canceled.count(), 1);
    QVERIFY(!QSettings().contains("output/lastSaveDirectory"));
}

// 选的文件夹写不进去时，截图不丢，可以另选位置，直到存好。
void OutputTest::failedSaveCanBeRetried()
{
    QTemporaryDir locked;
    QTemporaryDir directory;
    const QImage image = exported();
    setWritable(locked.path(), false);
    QString warning;
    QString type;
    answerDialogs({[&](QDialog *dialog) {
                       auto *files = qobject_cast<QFileDialog *>(dialog);
                       files->setDirectory(locked.path());
                       QTest::keyClicks(fileTypes(files), "WebP");
                       QMetaObject::invokeMethod(files, "accept");
                   },
                   [&](QDialog *dialog) {
                       auto *box = qobject_cast<QMessageBox *>(dialog);
                       warning = box->text() + box->informativeText();
                       box->close();
                   },
                   [&](QDialog *dialog) {
                       auto *files = qobject_cast<QFileDialog *>(dialog);
                       type = fileTypes(files)->currentText();
                       files->setDirectory(directory.path());
                       QMetaObject::invokeMethod(files, "accept");
                   }});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(toolbar(), "保存");
    setWritable(locked.path(), true);
    QCOMPARE(finished.count(), 1);
    QVERIFY2(warning.startsWith("无法保存截图") && warning.contains(QDir::toNativeSeparators(locked.path())),
             qPrintable(warning));
    // 不用再选一次格式。
    QVERIFY2(type.startsWith("WebP"), qPrintable(type));
    const QStringList names = QDir(directory.path()).entryList(QDir::Files);
    QCOMPARE(names.size(), 1);
    QVERIFY2(names.first().endsWith(".webp"), qPrintable(names.first()));
    QImage saved = QImage(directory.filePath(names.first())).convertToFormat(image.format());
    saved.setDevicePixelRatio(kScale);
    QCOMPARE(difference(saved, image), "");
    // 存好的截图以后还能翻回来看。
    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), image), "");
}

void OutputTest::imageCanBeSavedInEachFormat_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<QByteArray>("content");
    // 每个颜色通道最多差多少。
    QTest::addColumn<int>("tolerance");
    QTest::newRow("PNG") << "png" << QByteArray("png") << 0;
    QTest::newRow("WebP") << "webp" << QByteArray("webp") << 0;
    QTest::newRow("JPG") << "jpg" << QByteArray("jpeg") << 40;
    QTest::newRow("AVIF") << "avif" << QByteArray() << 0;
}

void OutputTest::imageCanBeSavedInEachFormat()
{
    QFETCH(QString, suffix);
    QFETCH(QByteArray, content);
    QFETCH(int, tolerance);
    openWithSelection(gradientFrame());
    // 彩色的细线最容易在压缩时发糊。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {301, 251});
    closeTool();
    const QImage image = exported();
    QTemporaryDir directory;
    saveWith([&](QFileDialog *dialog) {
        dialog->setDirectory(directory.path());
        QTest::keyClicks(fileTypes(dialog), QTest::currentDataTag());
        QMetaObject::invokeMethod(dialog, "accept");
    });
    const QFileInfoList files = QDir(directory.path()).entryInfoList(QDir::Files);
    QCOMPARE(files.size(), 1);
    const QString path = files.first().filePath();
    // 扩展名跟着选的格式变，名字的其他部分不变。
    QVERIFY2(
        QRegularExpression("^截图 [\\d-]{10} [\\d.]{8}\\." + suffix + "$").match(files.first().fileName()).hasMatch(),
        qPrintable(path));
    QCOMPARE(QImageReader::imageFormat(path), content);
    const QImage saved = writtenAvif.isNull() ? QImage(path) : writtenAvif;
    QCOMPARE(saved.colorSpace(), image.colorSpace());
    QCOMPARE(saved.size(), image.size());
    int worst = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb from = image.pixel(x, y);
            const QRgb to = saved.pixel(x, y);
            worst = std::max({worst, std::abs(qRed(from) - qRed(to)), std::abs(qGreen(from) - qGreen(to)),
                              std::abs(qBlue(from) - qBlue(to))});
        }
    }
    QVERIFY2(worst <= tolerance, qPrintable(QString::number(worst)));
}

// 在 macOS 的对话框里换成 JPG，得到的扩展名是 jpeg。
void OutputTest::savedJpgHasUsualSuffix()
{
    QTemporaryDir directory;
    const auto save = [&](const QString &name) {
        openWithSelection();
        saveWith([&](QFileDialog *dialog) {
            QTest::keyClicks(fileTypes(dialog), "JPG");
            // 用户同意了替换已有的文件。
            dialog->setOption(QFileDialog::DontConfirmOverwrite);
            dialog->findChild<QLineEdit *>("fileNameEdit")->setText(directory.filePath(name));
            QMetaObject::invokeMethod(dialog, "accept");
        });
        return QDir(directory.path()).entryList(QDir::Files);
    };
    QCOMPARE(save("1.5 倍.jpeg"), QStringList{"1.5 倍.jpg"});
    // 对话框没有问过要不要替换 1.5 倍.jpg，所以不能动它。
    const QString existing = directory.filePath("1.5 倍.jpg");
    QVERIFY(QFile::resize(existing, 3));
    QCOMPARE(save("1.5 倍.jpeg"), (QStringList{"1.5 倍.jpeg", "1.5 倍.jpg"}));
    QCOMPARE(QFileInfo(existing).size(), 3);
    // 同意替换 1.5 倍.jpeg 以后，换掉的就是它。
    QVERIFY(QFile::remove(existing));
    QCOMPARE(save("1.5 倍.jpeg"), QStringList{"1.5 倍.jpeg"});
}

void OutputTest::defaultImageFormatCanBeChosen()
{
    QTemporaryDir directory;
    QString type;
    QString name;
    // 按 ⌘S，记下对话框一开始选的格式和文件名，再换成 change 保存。
    const auto saveAs = [&](const QString &change) {
        openWithSelection();
        saveWith([&](QFileDialog *dialog) {
            type = fileTypes(dialog)->currentText();
            name = fileName(dialog);
            dialog->setDirectory(directory.path());
            QTest::keyClicks(fileTypes(dialog), change);
            QMetaObject::invokeMethod(dialog, "accept");
        });
    };
    openSettingsPage("截图");
    QCOMPARE(chosenOption(), "PNG");
    saveAs("PNG");
    QVERIFY2(type.startsWith("PNG") && name.endsWith(".png"), qPrintable(type + name));

    chooseOption("截图", "WebP");
    saveAs("JPG");
    QVERIFY2(type.startsWith("WebP") && name.endsWith(".webp"), qPrintable(type + name));
    // 在对话框里换的格式只用这一次。
    saveAs("WebP");
    QVERIFY2(type.startsWith("WebP") && name.endsWith(".webp"), qPrintable(type + name));
    openSettingsPage("截图");
    QCOMPARE(chosenOption(), "WebP");
}

// 图片比格式的上限还长时不能选它，免得截好的长图存不下来。
void OutputTest::tooLongImageIsSavedInAnotherFormat_data()
{
    QTest::addColumn<int>("height");
    // 宽和高最多 16383 像素。
    QTest::newRow("WebP") << 16400;
#ifdef Q_OS_WIN
    // Windows 版用的编码器最多 8704 像素。
    QTest::newRow("AVIF") << 8800;
#endif
}

void OutputTest::tooLongImageIsSavedInAnotherFormat()
{
    QFETCH(int, height);
    const QString format = QTest::currentDataTag();
    chooseOption("截图", format);
    ScrollingPage page({1360, height + 600});
    startLongCapture(page);
    page.scrollTo({0, height - 600}, 400);
    QTemporaryDir directory;
    const QString path = directory.filePath("长图.png");
    QStringList types;
    QString chosen;
    saveWith([&](QFileDialog *dialog) {
        types = dialog->nameFilters();
        chosen = fileTypes(dialog)->currentText();
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(QImage(path).size(), QSize(1000, height));
    QVERIFY2(chosen.startsWith("PNG"), qPrintable(chosen));
    QVERIFY(types.filter(format).isEmpty());
    QVERIFY(!types.filter("JPG").isEmpty());
}

static const bool registered = registerTest<OutputTest>();

#include "OutputTest.moc"
