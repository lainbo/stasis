#include "output/ImageOutput.h"

#include "ui/Alerts.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>
#include <QSettings>
#include <QStandardPaths>

namespace stasis::output {

namespace {

constexpr auto kLastSaveDirKey = "output/lastSaveDirectory";

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::output", text);
}

} // namespace

void copyImage(const QImage &image)
{
    QGuiApplication::clipboard()->setImage(image);
}

void saveImageWithDialog(const QImage &image)
{
    QSettings settings;
    const QString directory =
        settings.value(kLastSaveDirKey, QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).toString();
    const QString fileName = QDateTime::currentDateTime().toString(tr("'截图 'yyyy-MM-dd HH.mm.ss'.png'"));

    const QString path = QFileDialog::getSaveFileName(nullptr, tr("保存截图"), QDir(directory).filePath(fileName),
                                                      tr("PNG 图片 (*.png)"));
    if (path.isEmpty())
        return;
    settings.setValue(kLastSaveDirKey, QFileInfo(path).absolutePath());

    QImageWriter writer(path, "png");
    if (!writer.write(image)) {
        ui::showWarning(
            tr("无法保存截图"),
            tr("没能写入 %1，可能是没有权限，或者磁盘满了。请换一个文件夹再试。").arg(QDir::toNativeSeparators(path)));
    }
}

} // namespace stasis::output
