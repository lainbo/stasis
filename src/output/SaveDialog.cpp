#include "output/SaveDialog.h"

#include "ui/Alerts.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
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

QString askSavePath(const QString &title, const QString &fileName, const QString &filter, QString *selectedFilter)
{
    QSettings settings;
    const QString directory =
        settings.value(kLastSaveDirKey, QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).toString();
    const QString path =
        QFileDialog::getSaveFileName(nullptr, title, QDir(directory).filePath(fileName), filter, selectedFilter);
    if (!path.isEmpty())
        settings.setValue(kLastSaveDirKey, QFileInfo(path).absolutePath());
    return path;
}

void showSaveError(const QString &title, const QString &path)
{
    ui::showWarning(
        title,
        tr("没能写入 %1，可能是没有权限，或者磁盘满了。请换一个文件夹再试。").arg(QDir::toNativeSeparators(path)));
}

} // namespace stasis::output
