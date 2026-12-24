#include "support/Fixture.h"

#include "output/ImageOutput.h"

#include <QApplication>
#include <QClipboard>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>

// 不弹出对话框，直接保存到设置好的文件夹。
class DirectSaveTest : public Fixture {
    Q_OBJECT

private slots:
    void directSavingCanBeChosen();
    void imageIsSavedDirectly_data();
    void imageIsSavedDirectly();
    void copiedImageIsAlsoSaved_data();
    void copiedImageIsAlsoSaved();
    void directSavingKeepsExistingFiles();
    void directSavingDoesNotWait();
    void directlySavedCaptureIsKept();
    void tooLongImageIsSavedDirectly();
    void pinIsSavedDirectly();
    void unsavedImageCanBeSavedElsewhere();
    void brokenImageIsNotLeft();
    void unsavedImagesWaitForCapture();

private:
    // 在设置的“截图”里勾选 name，再框选一次。
    void turnOnSaving(const QString &name);
    // 等后台写完，返回直接保存的图片，从旧到新。
    QStringList savedImages() const;
    // 直接保存的唯一一张图片，和导出的图片一样带有缩放比例。
    QImage savedImage() const;
};

namespace {

const QString kSaveDirectly = "直接保存，不弹出对话框";
const QString kSaveCopies = "复制时也保存一份";
const QRegularExpression kImageName("^截图 \\d{4}-\\d\\d-\\d\\d \\d\\d\\.\\d\\d\\.\\d\\d\\.png$");

} // namespace

void DirectSaveTest::turnOnSaving(const QString &name)
{
    openSettingsPage("截图");
    QCheckBox *option = settingsOption(name);
    QVERIFY2(option, qPrintable("没有选项：" + name));
    QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(10, option->height() / 2));
    QVERIFY(option->isChecked());
    openWithSelection(gradientFrame());
}

QStringList DirectSaveTest::savedImages() const
{
    QThreadPool::globalInstance()->waitForDone();
    return QDir(m_imageDir).entryList(QDir::Files, QDir::Time | QDir::Reversed);
}

QImage DirectSaveTest::savedImage() const
{
    const QStringList names = savedImages();
    if (names.size() != 1)
        return {};
    QImage image = QImage(QDir(m_imageDir).filePath(names.first()));
    image.convertTo(QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(kScale);
    return image;
}

void DirectSaveTest::directSavingCanBeChosen()
{
    const auto shownFolder = [this] { return m_settings->findChild<QLabel *>("imageDirectory")->toolTip(); };
    // “保存到”这一行里颜色最深的地方有多深。
    const auto darkness = [this] {
        const QImage row = m_settings->findChild<QLabel *>("imageDirectory")->parentWidget()->grab().toImage();
        int darkest = 255;
        for (int y = 0; y < row.height(); ++y) {
            for (int x = 0; x < row.width() / 4; ++x)
                darkest = std::min(darkest, qGray(row.pixel(x, y)));
        }
        return 255 - darkest;
    };
    const auto click = [this](const QString &name) {
        QCheckBox *option = settingsOption(name);
        QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(10, option->height() / 2));
    };
    // 没有选过时是系统的“图片”文件夹，两种都不用时改不了它。
    QSettings().remove("output/imageDirectory");
    openSettingsPage("截图");
    QVERIFY(settingsOption(kSaveDirectly) && !settingsOption(kSaveDirectly)->isChecked());
    QVERIFY(settingsOption(kSaveCopies) && !settingsOption(kSaveCopies)->isChecked());
    QCOMPARE(shownFolder(),
             QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)));
    const int unused = darkness();
    answerDialogs({[](QDialog *dialog) { dialog->reject(); }});
    clickPushButton(m_settings.get(), "更改…");
    QVERIFY(!QApplication::activeModalWidget());
    for (const QString &name : {kSaveDirectly, kSaveCopies}) {
        click(name);
        QVERIFY(darkness() > unused + 50);
        click(name);
        QCOMPARE(darkness(), unused);
    }

    click(kSaveDirectly);
    const QString before = shownFolder();
    // 前面安排的取消用在这里。
    clickPushButton(m_settings.get(), "更改…");
    QCOMPARE(shownFolder(), before);
    QTemporaryDir directory;
    answerDialogs({[&](QDialog *dialog) {
        qobject_cast<QFileDialog *>(dialog)->setDirectory(directory.path());
        QMetaObject::invokeMethod(dialog, "accept");
    }});
    clickPushButton(m_settings.get(), "更改…");
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(directory.path()));

    // 重新打开设置，选好的还在。
    openSettingsPage("截图");
    QVERIFY(settingsOption(kSaveDirectly)->isChecked());
    QVERIFY(!settingsOption(kSaveCopies)->isChecked());
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(directory.path()));
    openWithSelection();
    clickButton(toolbar(), "保存");
    QCOMPARE(savedImages(), QStringList());
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files).size(), 1);
}

void DirectSaveTest::imageIsSavedDirectly_data()
{
    QTest::addColumn<bool>("isLong");
    QTest::addColumn<bool>("usesKey");
    QTest::newRow("按钮") << false << false;
    QTest::newRow("快捷键") << false << true;
    QTest::newRow("长截图的按钮") << true << false;
    QTest::newRow("长截图的快捷键") << true << true;
}

void DirectSaveTest::imageIsSavedDirectly()
{
    QFETCH(bool, isLong);
    QFETCH(bool, usesKey);
    turnOnSaving(kSaveDirectly);
    // 标注也在里面。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {301, 251});
    closeTool();
    QImage image = exported();
    ScrollingPage page;
    if (isLong) {
        startLongCapture(page);
        page.scrollTo({0, 500});
        image = page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 500));
    }
    QGuiApplication::clipboard()->setText("原来的内容");
    QWidget *bar = isLong ? scrollToolbar() : toolbar();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    previousAppRestored = false;
    if (usesKey)
        QTest::keySequence(isLong ? bar : m_overlay, QKeySequence::Save);
    else
        clickButton(bar, "保存");
    // 截图界面马上关闭，回到原来的程序，不弹出对话框。
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible() && !scrollToolbar());
    QVERIFY(previousAppRestored);
    QVERIFY(!QApplication::activeModalWidget());

    QCOMPARE(savedImages().size(), 1);
    QVERIFY2(kImageName.match(savedImages().first()).hasMatch(), qPrintable(savedImages().first()));
    const QImage saved = savedImage();
    QCOMPARE(difference(saved, image), "");
    QCOMPARE(saved.colorSpace(), QColorSpace(QColorSpace::DisplayP3));
    QCOMPARE(qRound(saved.dotsPerMeterX() * 0.0254), kImageDpi);
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");
}

void DirectSaveTest::copiedImageIsAlsoSaved_data()
{
    QTest::addColumn<QString>("way");
    for (const char *way : {"按钮", "快捷键", "回车", "双击"})
        QTest::newRow(way) << way;
}

void DirectSaveTest::copiedImageIsAlsoSaved()
{
    QFETCH(QString, way);
    turnOnSaving(kSaveCopies);
    const QImage image = exported();
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    if (way == "按钮")
        clickButton(toolbar(), "复制");
    else if (way == "快捷键")
        QTest::keySequence(m_overlay, QKeySequence::Copy);
    else if (way == "回车")
        QTest::keyClick(m_overlay, Qt::Key_Return);
    else
        doubleClick(m_overlay, kSelection.center());
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
    QCOMPARE(savedImages().size(), 1);
    QVERIFY2(kImageName.match(savedImages().first()).hasMatch(), qPrintable(savedImages().first()));
    QCOMPARE(difference(savedImage(), image), "");

    // 只在截图界面里复制时保存。
    copiedPin(pinSelection(gradientFrame()));
    QCOMPARE(savedImages().size(), 1);
    // 点保存时仍然弹出对话框。
    openWithSelection();
    bool asked = false;
    saveWith([&](QFileDialog *dialog) {
        asked = true;
        dialog->reject();
    });
    QVERIFY(asked);
    QCOMPARE(savedImages().size(), 1);
}

void DirectSaveTest::directSavingKeepsExistingFiles()
{
    turnOnSaving(kSaveDirectly);
    const QDir directory(m_imageDir);
    // 接下来几秒的名字都有了。
    QStringList existing;
    const QDateTime now = QDateTime::currentDateTime();
    for (int second = 0; second < 20; ++second) {
        existing.append(now.addSecs(second).toString("'截图 'yyyy-MM-dd HH.mm.ss'.png'"));
        QFile file(directory.filePath(existing.last()));
        QVERIFY(file.open(QFile::WriteOnly));
        file.write("原来的文件");
    }
    PinnedImage *pin = pinSelection(gradientFrame());
    const QImage image = copiedPin(pin);
    // 同一秒里保存两张。
    QVERIFY(QTest::qWaitFor([] { return QTime::currentTime().msec() < 200; }));
    choosePinMenu(pin, "保存图片");
    choosePinMenu(pin, "保存图片");
    QStringList names = savedImages();
    QCOMPARE(names.size(), existing.size() + 2);
    for (const QString &name : std::as_const(existing)) {
        QFile file(directory.filePath(name));
        QVERIFY(file.open(QFile::ReadOnly));
        QCOMPARE(file.readAll(), "原来的文件");
        names.removeOne(name);
    }
    names.sort();
    const QString name = names.first().section(" (", 0, 0);
    QCOMPARE(names, (QStringList{name + " (2).png", name + " (3).png"}));
    QVERIFY(existing.contains(name + ".png"));
    for (const QString &added : std::as_const(names))
        QCOMPARE(QImage(directory.filePath(added)).size(), image.size());
}

// 保存大图片要好几秒，不用等它写完就能开始下一次截图。
void DirectSaveTest::directSavingDoesNotWait()
{
    turnOnSaving(kSaveDirectly);
    const QImage image = exported();
    BusyThreads busy;
    clickButton(toolbar(), "保存");
    openWithSelection(grayFrame());
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(QDir(m_imageDir).entryList(QDir::Files), QStringList());
    busy.release();
    QCOMPARE(difference(savedImage(), image), "");
}

void DirectSaveTest::directlySavedCaptureIsKept()
{
    turnOnSaving(kSaveDirectly);
    const QImage image = exported();
    clickButton(toolbar(), "保存");
    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), image), "");
}

// 默认的格式存不下这么长的图片时，直接保存成 PNG。
void DirectSaveTest::tooLongImageIsSavedDirectly()
{
    chooseOption("截图", "WebP");
    turnOnSaving(kSaveDirectly);
    clickButton(toolbar(), "保存");
    QCOMPARE(savedImages().size(), 1);
    QVERIFY2(savedImages().first().endsWith(".webp"), qPrintable(savedImages().first()));
    QCOMPARE(QImageReader::imageFormat(QDir(m_imageDir).filePath(savedImages().first())), "webp");

    QVERIFY(QFile::remove(QDir(m_imageDir).filePath(savedImages().first())));
    ScrollingPage page({1360, 17000});
    startLongCapture(page);
    page.scrollTo({0, 15800}, 400);
    clickButton(scrollToolbar(), "保存");
    QCOMPARE(savedImages().size(), 1);
    QVERIFY2(kImageName.match(savedImages().first()).hasMatch(), qPrintable(savedImages().first()));
    QCOMPARE(savedImage().size(), QSize(1000, 16400));
}

void DirectSaveTest::pinIsSavedDirectly()
{
    turnOnSaving(kSaveDirectly);
    PinnedImage *pin = pinSelection(gradientFrame());
    const QImage image = copiedPin(pin);
    // 不弹出对话框，所以留在正在使用的程序里，菜单里也没有省略号。
    appActivated = false;
    choosePinMenu(pin, "保存图片");
    QVERIFY(!appActivated);
    QCOMPARE(difference(savedImage(), image), "");
    QVERIFY(pin->isVisible());
}

// 文件夹写不进去时（例如移动硬盘拔掉了），图片不丢，让用户另选位置，直到存好或者取消。
void DirectSaveTest::unsavedImageCanBeSavedElsewhere()
{
    QTemporaryDir locked;
    QTemporaryDir directory;
    QStringList warnings;
    QStringList names;
    bool inFront = true;
    const auto closeWarning = [&](QDialog *dialog) {
        // 本程序要先到前台，否则提示可能被别的窗口挡住。
        inFront = inFront && appActivated && !previousAppRestored;
        auto *box = qobject_cast<QMessageBox *>(dialog);
        warnings.append(box->text() + box->informativeText());
        box->close();
    };
    const auto chooseIn = [&](const QTemporaryDir &folder) {
        return [&](QDialog *dialog) {
            auto *files = qobject_cast<QFileDialog *>(dialog);
            names.append(fileName(files));
            files->setDirectory(folder.path());
            QMetaObject::invokeMethod(files, "accept");
        };
    };
    turnOnSaving(kSaveDirectly);
    const QImage image = exported();
    QVERIFY(QDir(m_imageDir).removeRecursively());
    setWritable(locked.path(), false);
    answerDialogs({closeWarning, chooseIn(locked), closeWarning, chooseIn(directory)});
    clickButton(toolbar(), "保存");
    // 截图时在前台，现在回到了原来的程序。
    QVERIFY(previousAppRestored);
    appActivated = false;
    previousAppRestored = false;
    QTRY_VERIFY(previousAppRestored);
    setWritable(locked.path(), true);
    QVERIFY(inFront);
    QCOMPARE(warnings.size(), 2);
    QVERIFY2(warnings[0].startsWith("无法保存截图") && warnings[0].contains(QDir::toNativeSeparators(m_imageDir)),
             qPrintable(warnings[0]));
    QVERIFY2(warnings[1].contains(QDir::toNativeSeparators(locked.path())), qPrintable(warnings[1]));
    // 对话框里的文件名还是截图时的时间。
    QVERIFY2(kImageName.match(names.first()).hasMatch(), qPrintable(names.first()));
    QCOMPARE(names, QStringList(2, names.first()));
    QImage saved = QImage(directory.filePath(names.first())).convertToFormat(image.format());
    saved.setDevicePixelRatio(kScale);
    QCOMPARE(difference(saved, image), "");
    // 不自己重新建立文件夹，移动硬盘接回来以后会认不出原来的。
    QVERIFY(!QDir(m_imageDir).exists());
}

// 磁盘满了，文件只写了一半。
void DirectSaveTest::brokenImageIsNotLeft()
{
    chooseOption("截图", "AVIF");
    turnOnSaving(kSaveDirectly);
    diskFull = true;
    QString warning;
    bool canceled = false;
    answerDialogs({[&](QDialog *dialog) {
                       warning = qobject_cast<QMessageBox *>(dialog)->text();
                       dialog->close();
                   },
                   [&](QDialog *dialog) {
                       dialog->reject();
                       canceled = true;
                   }});
    clickButton(toolbar(), "保存");
    QTRY_VERIFY(canceled);
    QCOMPARE(warning, "无法保存截图");
    QCOMPARE(writtenAvif.size(), kSelection.size() * kScale);
    QCOMPARE(savedImages(), QStringList());
}

// 截图界面盖住整个屏幕，这时弹出的对话框看不到，也没法继续截图。
void DirectSaveTest::unsavedImagesWaitForCapture()
{
    turnOnSaving(kSaveDirectly);
    QVERIFY(QDir(m_imageDir).removeRecursively());
    QStringList titles;
    bool captureEnded = false;
    bool onTime = true;
    const auto close = [&](QDialog *dialog) {
        onTime = onTime && captureEnded && output::isAskingAboutUnsaved();
        const auto *box = qobject_cast<QMessageBox *>(dialog);
        titles.append(box ? box->text() : dialog->windowTitle());
        dialog->reject();
    };
    answerDialogs({close, close, close, close});

    BusyThreads busy;
    clickButton(toolbar(), "保存");
    // Application 在开始和结束截图时这样通知。
    output::setCapturing(true);
    openWithSelection(gradientFrame());
    busy.release();
    QTest::qWait(100);
    QCOMPARE(titles, QStringList());
    QVERIFY(!output::isAskingAboutUnsaved());

    // 第二张也没能写入，和第一张依次提示。
    clickButton(toolbar(), "保存");
    previousAppRestored = false;
    captureEnded = true;
    output::setCapturing(false);
    QTRY_COMPARE(titles.size(), 4);
    QTRY_VERIFY(previousAppRestored);
    QCOMPARE(titles, (QStringList{"无法保存截图", "保存截图", "无法保存截图", "保存截图"}));
    QVERIFY(onTime);
    QVERIFY(!output::isAskingAboutUnsaved());
}

static const bool registered = registerTest<DirectSaveTest>();

#include "DirectSaveTest.moc"
