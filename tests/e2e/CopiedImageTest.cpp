#include "support/Fixture.h"

#include "capture/CopiedScreenshot.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QCursor>
#include <QImageWriter>
#include <QMimeData>
#include <QUrl>

namespace {

constexpr QPoint kMouse(400, 300);

// 其他程序里的图片：左边红，右边半透明的蓝，下面一条绿。上下左右都不对称，方向错了也能查出来。
QImage picture(const QSize &size = {300, 200})
{
    QImage image(size, QImage::Format_ARGB32);
    image.fill(QColor(230, 40, 20));
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(QRect(size.width() / 2, 0, size.width() / 2, size.height()), QColor(20, 60, 230, 128));
    painter.fillRect(QRect(0, size.height() * 3 / 4, size.width(), size.height() / 4), QColor(30, 180, 60));
    return image;
}

QImage opaquePicture()
{
    return picture().convertToFormat(QImage::Format_RGB32);
}

// 复制文件时，访达还会放一张文件的图标。
void copyFiles(const QStringList &paths)
{
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls.append(QUrl::fromLocalFile(path));
    QImage icon(64, 64, QImage::Format_RGBA8888);
    icon.fill(Qt::gray);
    auto *data = new QMimeData;
    data->setUrls(urls);
    data->setImageData(icon);
    QGuiApplication::clipboard()->setMimeData(data);
}

// 屏幕上看到的贴图，颜色从屏幕的色彩空间换算成 sRGB。
QImage seen(PinnedImage *pin)
{
    QImage image(pin->size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    pin->render(&image);
    image.setColorSpace(QColorSpace::DisplayP3);
    return image.convertedToColorSpace(QColorSpace::SRgb);
}

// 透明的程度也要一样。换算颜色时可能相差一点。
bool looksExactly(const QImage &actual, const QImage &expected)
{
    if (actual.size() != expected.size())
        return false;
    for (int y = 0; y < actual.height(); ++y) {
        for (int x = 0; x < actual.width(); ++x) {
            const QColor a = actual.pixelColor(x, y);
            const QColor b = expected.pixelColor(x, y);
            const auto differs = [](int first, int second) { return std::abs(first - second) > 4; };
            if (differs(a.red(), b.red()) || differs(a.green(), b.green()) || differs(a.blue(), b.blue())
                || differs(a.alpha(), b.alpha()))
                return false;
        }
    }
    return true;
}

} // namespace

// 固定在其他程序里复制的图片。
class CopiedImageTest : public Fixture {
    Q_OBJECT

private slots:
    void nothingIsPinnedWithoutImage();
    void imageAppearsAtMouse_data();
    void imageAppearsAtMouse();
    void imageIsSharpOnScaledScreen();
    void imageStaysInsideScreen_data();
    void imageStaysInsideScreen();
    void sameImageIsPinnedOnce();
    void screenshotIsPinnedWhenClipboardHasNoImage();
#ifdef Q_OS_WIN
    void transparentImageFromBrowserKeepsItsColors();
#endif
    void copiedFileIsPinned();
#ifdef Q_OS_MACOS
    void imageIsPinnedWhenItsFileIsPrivate();
#endif
    void rotatedPhotoIsUpright();
    void imageCanBeAnnotated();
    void secretsOnTransparentImageAreCovered();

private:
    // 复制 image，按快捷键，返回新出现的贴图。
    PinnedImage *copyAndPin(const QImage &image)
    {
        QGuiApplication::clipboard()->setImage(image);
        return pinCopied();
    }
    PinnedImage *pinCopied()
    {
        const QList<PinnedImage *> before = pins();
        if (!pinCopiedImage())
            return nullptr;
        const QList<PinnedImage *> after = pins();
        const auto added = std::ranges::find_if(after, [&](PinnedImage *pin) { return !before.contains(pin); });
        return added != after.end() && (*added)->isVisible() ? *added : nullptr;
    }
    void closePin(PinnedImage *pin)
    {
        const qsizetype count = pins().size();
        doubleClick(pin, pin->rect().center());
        QVERIFY(QTest::qWaitFor([&] { return pins().size() == count - 1; }));
    }
};

// 每个测试类单独运行，这时还没有复制过截图。
void CopiedImageTest::nothingIsPinnedWithoutImage()
{
    QGuiApplication::clipboard()->clear();
    QVERIFY(!pinCopiedImage());
    QGuiApplication::clipboard()->setText("文字");
    QVERIFY(!pinCopiedImage());
    QVERIFY(pins().isEmpty());
}

void CopiedImageTest::imageAppearsAtMouse_data()
{
    QTest::addColumn<QImage>("image");
    // 看上去的样子，颜色是 sRGB。
    QTest::addColumn<QImage>("expected");
    QImage tagged = picture().convertToFormat(QImage::Format_RGBA8888);
    tagged.setColorSpace(QColorSpace::SRgb);
    QTest::newRow("半透明") << tagged << picture();
    QTest::newRow("没有写明色彩空间") << picture() << picture();
    QImage wide = opaquePicture();
    wide.setColorSpace(QColorSpace::SRgb);
    QTest::newRow("广色域") << wide.convertedToColorSpace(QColorSpace::DisplayP3) << opaquePicture();
    QTest::newRow("红蓝顺序相反") << opaquePicture().convertToFormat(QImage::Format_RGBX8888) << opaquePicture();
    QTest::newRow("256 色") << opaquePicture().convertToFormat(QImage::Format_Indexed8) << opaquePicture();
    QTest::newRow("16 位") << opaquePicture().convertToFormat(QImage::Format_RGBX64) << opaquePicture();
    const QImage gray = opaquePicture().convertToFormat(QImage::Format_Grayscale8);
    QTest::newRow("灰度") << gray << gray;
}

void CopiedImageTest::imageAppearsAtMouse()
{
    QFETCH(QImage, image);
    QFETCH(QImage, expected);
    QCursor::setPos(kMouse);
    PinnedImage *pin = copyAndPin(image);
    QVERIFY(pin);
    QCOMPARE(pin->geometry(), QRect(kMouse - QPoint(150, 100), QSize(300, 200)));
    QVERIFY(looksExactly(seen(pin), expected));
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
    // 从贴图复制出来的和原来的一样。
    QVERIFY(looksExactly(copiedPin(pin).convertedToColorSpace(QColorSpace::SRgb), expected));
}

// 图片的一个像素对应屏幕的一个物理像素，别的截图工具截的图和截的时候一样大。
void CopiedImageTest::imageIsSharpOnScaledScreen()
{
    const SecondScreen second;
    const QPoint mouse = QGuiApplication::screens().last()->geometry().center();
    QCursor::setPos(mouse);
    PinnedImage *pin = copyAndPin(picture());
    QVERIFY(pin);
    QCOMPARE(pin->geometry(), QRect(mouse - QPoint(75, 50), QSize(150, 100)));
    QCOMPARE(SecondScreen::place(pin).size(), QSize(300, 200));
}

void CopiedImageTest::imageStaysInsideScreen_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QPoint>("mouse");
    QTest::addColumn<QRect>("place");
    // 主屏幕是 800×800。
    QTest::newRow("鼠标在左上角") << QSize(300, 200) << QPoint(5, 5) << QRect(0, 0, 300, 200);
    QTest::newRow("鼠标在右下角") << QSize(300, 200) << QPoint(795, 795) << QRect(500, 600, 300, 200);
    QTest::newRow("比屏幕宽") << QSize(1600, 400) << QPoint(300, 400) << QRect(0, 300, 800, 200);
    QTest::newRow("很长") << QSize(400, 3200) << QPoint(300, 400) << QRect(250, 0, 100, 800);
}

void CopiedImageTest::imageStaysInsideScreen()
{
    QFETCH(QSize, size);
    QFETCH(QPoint, mouse);
    QCOMPARE(QGuiApplication::primaryScreen()->geometry(), QRect(0, 0, 800, 800));
    QCursor::setPos(mouse);
    PinnedImage *pin = copyAndPin(picture(size));
    QVERIFY(pin);
    QTEST(pin->geometry(), "place");
}

void CopiedImageTest::sameImageIsPinnedOnce()
{
    QCursor::setPos(kMouse);
    PinnedImage *pin = copyAndPin(picture());
    QVERIFY(pin);
    // 已经固定着时，再按一次或者又复制一次，都不会多出一张。
    QVERIFY(!pinCopied());
    QVERIFY(!copyAndPin(picture()));
    QCOMPARE(pins(), QList{pin});
    // 换一张图片时，原来那张还在。
    PinnedImage *other = copyAndPin(opaquePicture());
    QVERIFY(other);
    QCOMPARE(pins().size(), 2);
    // 关掉以后可以再固定，出现在鼠标现在的位置。
    closePin(other);
    QCursor::setPos(kMouse + QPoint(100, 50));
    other = pinCopied();
    QVERIFY(other);
    QCOMPARE(other->geometry().topLeft(), kMouse + QPoint(100, 50) - QPoint(150, 100));
}

// 剪贴板里有图片时固定它，换成文字以后固定的仍然是上次复制的截图。
void CopiedImageTest::screenshotIsPinnedWhenClipboardHasNoImage()
{
    openWithSelection(gradientFrame());
    const QImage screenshot = exported();
    clickButton(toolbar(), "复制");
    QCursor::setPos(kMouse);
    PinnedImage *pin = copyAndPin(picture());
    QVERIFY(pin);
    QVERIFY(looksExactly(seen(pin), picture()));

    QGuiApplication::clipboard()->setText("文字");
    PinnedImage *pinnedScreenshot = pinCopied();
    QVERIFY(pinnedScreenshot);
    QCOMPARE(pinnedScreenshot->geometry(), kSelection);
    QCOMPARE(difference(shownPin(pinnedScreenshot), screenshot), "");
    QCOMPARE(QGuiApplication::clipboard()->text(), "文字");
}

#ifdef Q_OS_WIN
// Chrome 同时放 PNG 和位图。位图里半透明的颜色已经乘过透明度，却没有写明。
void CopiedImageTest::transparentImageFromBrowserKeepsItsColors()
{
    QImage bitmap = picture().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    bitmap.reinterpretAsFormat(QImage::Format_ARGB32);
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(picture().save(&buffer, "PNG"));
    const auto pinFromBrowser = [&](const QByteArray &file) {
        auto *data = new QMimeData;
        data->setData("application/x-qt-windows-mime;value=\"PNG\"", file);
        data->setImageData(bitmap);
        QGuiApplication::clipboard()->setMimeData(data);
        return pinCopied();
    };
    QCursor::setPos(kMouse);
    PinnedImage *pin = pinFromBrowser(png);
    QVERIFY(pin);
    QVERIFY(looksExactly(seen(pin), picture()));
    QVERIFY(!pinFromBrowser(png));
    // PNG 打不开时仍然能固定。
    QVERIFY(pinFromBrowser("损坏"));
}
#endif

void CopiedImageTest::copiedFileIsPinned()
{
    const QTemporaryDir directory;
    const QString image = directory.filePath("图片.png");
    const QString note = directory.filePath("说明.txt");
    const QString missing = directory.filePath("已经删除.png");
    QVERIFY(picture().save(image));
    QFile file(note);
    QVERIFY(file.open(QFile::WriteOnly) && file.write("文字") > 0);
    file.close();
    QCursor::setPos(kMouse);

    openWithSelection(plainFrame());
    clickButton(toolbar(), "复制");
    // 固定的是文件里的图片，不是文件的图标。
    copyFiles({note, image});
    PinnedImage *pin = pinCopied();
    QVERIFY(pin);
    QVERIFY(looksExactly(seen(pin), picture()));
    closePin(pin);
    // 没有能打开的图片时，和剪贴板里是文字时一样。
    copyFiles({note, missing});
    pin = pinCopied();
    QVERIFY(pin);
    QCOMPARE(pin->geometry(), kSelection);

    // 浏览器复制图片时，会带上图片的网址。
    auto *data = new QMimeData;
    data->setUrls({QUrl("https://example.com/picture.png")});
    data->setImageData(picture());
    QGuiApplication::clipboard()->setMimeData(data);
    pin = pinCopied();
    QVERIFY(pin);
    QVERIFY(looksExactly(seen(pin), picture()));
}

#ifdef Q_OS_MACOS
// 微信复制图片时，同时放图片和它自己文件夹里的文件，macOS 不让其他程序读这个文件。
void CopiedImageTest::imageIsPinnedWhenItsFileIsPrivate()
{
    const QTemporaryDir directory;
    const QString path = directory.filePath("图片.jpg");
    QVERIFY(picture().save(path));
    QVERIFY(QFile::setPermissions(path, {}));
    auto *data = new QMimeData;
    data->setUrls({QUrl::fromLocalFile(path)});
    data->setImageData(picture());
    QGuiApplication::clipboard()->setMimeData(data);
    QCursor::setPos(kMouse);
    PinnedImage *pin = pinCopied();
    QVERIFY(pin);
    QVERIFY(looksExactly(seen(pin), picture()));
}
#endif

// 手机拍的照片常常是横着存的，在文件里写明要转多少度。
void CopiedImageTest::rotatedPhotoIsUpright()
{
    const QTemporaryDir directory;
    const QString path = directory.filePath("照片.tiff");
    QImageWriter writer(path);
    writer.setTransformation(QImageIOHandler::TransformationRotate90);
    QVERIFY(writer.write(opaquePicture()));
    QCursor::setPos(kMouse);
    copyFiles({path});
    PinnedImage *pin = pinCopied();
    QVERIFY(pin);
    QVERIFY(looksExactly(seen(pin), opaquePicture().transformed(QTransform().rotate(90))));
}

// 标注和截图时一样。马赛克按像素取色，颜色不能变。
void CopiedImageTest::imageCanBeAnnotated()
{
    QCursor::setPos(kMouse);
    const QImage image = opaquePicture().convertToFormat(QImage::Format_RGBA8888);
    PinnedImage *pin = copyAndPin(image);
    QVERIFY(pin);
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    // 图片左上角在窗口里的位置。工具栏的宽度变化时，窗口会跟着移动。
    const auto start = [&] { return kMouse - QPoint(150, 100) - pin->pos(); };
    drag(pin, start() + QPoint(20, 20), start() + QPoint(120, 120));
    const QImage covered = copiedPin(pin);
    QVERIFY(looksExactly(covered.convertedToColorSpace(QColorSpace::SRgb), image));
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(pin, start() + QPoint(170, 20), start() + QPoint(270, 120));
    QRect drawn;
    for (const QPoint &pixel : changedPixels(covered, copiedPin(pin)))
        drawn |= QRect(pixel, QSize(1, 1));
    QVERIFY(!drawn.isEmpty());
    QVERIFY(QRect(165, 15, 110, 110).contains(drawn));
}

// 网页上的图片常常是透明背景上的黑字，智能打码也要认得出来。
void CopiedImageTest::secretsOnTransparentImageAreCovered()
{
    QImage image(600, 400, QImage::Format_ARGB32);
    image.fill(Qt::white);
    const QRect number(40, 40, 260, 40);
    QPainter painter(&image);
    QFont font(kInterfaceFont);
    font.setPixelSize(28);
    painter.setFont(font);
    painter.drawText(number, Qt::AlignLeft | Qt::AlignVCenter, "13812345678");
    painter.end();
    const QRect code = drawQr(&image, {450, 250}, "https://example.com");
    // 越白的地方越透明。
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixel(x, y, qRgba(0, 0, 0, 255 - qGray(image.pixel(x, y))));
    }
    QCursor::setPos(kMouse);
    PinnedImage *pin = copyAndPin(image);
    QVERIFY(pin);
    annotatePin(pin);
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "盖住了 2 处，漏掉的点一下补上");
    const auto isOpaque = [covered = copiedPin(pin)](const QRect &area) {
        for (int y = area.top(); y <= area.bottom(); ++y) {
            for (int x = area.left(); x <= area.right(); ++x) {
                if (covered.pixelColor(x, y).alpha() != 255)
                    return false;
            }
        }
        return true;
    };
    QVERIFY(isOpaque(QRect(45, 50, 140, 20)));
    QVERIFY(isOpaque(code));
    // 其他地方仍然透明。
    QVERIFY(!isOpaque(QRect(100, 200, 50, 50)));
}

static const bool registered = registerTest<CopiedImageTest>();

#include "CopiedImageTest.moc"
