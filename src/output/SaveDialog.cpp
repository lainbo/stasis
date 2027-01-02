#include "output/SaveDialog.h"

#include "config/Setting.h"
#include "platform/Translation.h"
#include "ui/Alerts.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>

namespace stasis::output {

namespace {

const config::Setting<QString> kLastDirectory("output/lastSaveDirectory", {.staysHere = true});

using platform::tr;

} // namespace

QString askSavePath(const QString &title, const QString &fileName, const QString &filter, QString *selectedFilter)
{
    const QString directory =
        kLastDirectory.saved().value_or(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    const QString path =
        QFileDialog::getSaveFileName(nullptr, title, QDir(directory).filePath(fileName), filter, selectedFilter);
    if (!path.isEmpty())
        kLastDirectory.save(QFileInfo(path).absolutePath());
    return path;
}

void showSaveError(const QString &title, const QString &path)
{
    ui::showWarning(title, tr("save.failed.detail").arg(QDir::toNativeSeparators(path)));
}

} // namespace stasis::output
