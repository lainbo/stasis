#include "output/RecordingOutput.h"

#include "output/SaveDialog.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QUrl>

namespace stasis::output {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::output", text);
}

} // namespace

QString newRecordingPath(const QString &suffix)
{
    const QDir directory(QDir::temp().filePath(QStringLiteral("Stasis")));
    directory.mkpath(QStringLiteral("."));
    const QString name = QDateTime::currentDateTime().toString(tr("'录屏 'yyyy-MM-dd HH.mm.ss"));
    return directory.filePath(QStringLiteral("%1.%2").arg(name, suffix));
}

void copyFile(const QString &path)
{
    auto *data = new QMimeData;
    data->setUrls({QUrl::fromLocalFile(path)});
    QGuiApplication::clipboard()->setMimeData(data);
}

bool saveRecordingWithDialog(const QString &path)
{
    const QFileInfo recording(path);
    const QString target =
        askSavePath(tr("保存录屏"), recording.fileName(),
                    QStringLiteral("%1 (*.%2)").arg(recording.suffix().toUpper(), recording.suffix()));
    if (target.isEmpty())
        return false;
    // 对话框里已经问过用户要不要替换。
    QFile::remove(target);
    if (QFile::rename(path, target))
        return true;
    showSaveError(tr("无法保存录屏"), target);
    return false;
}

} // namespace stasis::output
