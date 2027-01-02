#include "output/RecordingOutput.h"

#include "config/Setting.h"
#include "output/SaveDialog.h"
#include "platform/FileManager.h"
#include "platform/Translation.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QStandardPaths>
#include <QUrl>

namespace stasis::output {

namespace {

const config::Setting<QString> kDirectory("recording/directory",
                                          {.isUsableHere = config::isFolderHere, .isPerSystem = true});
const config::Setting<QString> kLast("recording/last", {.staysHere = true});
const config::Setting<bool> kShowsInFolder("recording/showsInFolder");
// 系统只能打开并导出这种格式的录屏。
constexpr QLatin1StringView kTrimmableSuffix("mp4");

using platform::tr;

} // namespace

QString newRecordingPath(const QString &suffix)
{
    const QDir directory(QDir::temp().filePath(QStringLiteral("Stasis")));
    directory.mkpath(QStringLiteral("."));
    const QString name =
        tr("save.recording.name").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss")));
    return directory.filePath(QStringLiteral("%1.%2").arg(name, suffix));
}

void copyFile(const QString &path)
{
    auto *data = new QMimeData;
    data->setUrls({QUrl::fromLocalFile(path)});
    QGuiApplication::clipboard()->setMimeData(data);
}

QString recordingDirectory()
{
    return kDirectory.saved().value_or(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
}

void setRecordingDirectory(const QString &directory)
{
    kDirectory.save(directory);
}

bool opensRecordingFolder()
{
    return kShowsInFolder.saved().value_or(true);
}

void setOpensRecordingFolder(bool on)
{
    kShowsInFolder.save(on);
}

void revealRecording(const QString &path)
{
    if (opensRecordingFolder())
        platform::showInFolder(path);
}

QString saveRecording(const QString &path)
{
    const QFileInfo recording(path);
    QString target = QDir(recordingDirectory()).filePath(recording.fileName());
    while (!QFile::rename(path, target)) {
        showSaveError(tr("save.recording.failed"), target);
        target = askSavePath(tr("save.recording"), recording.fileName(),
                             QStringLiteral("%1 (*.%2)").arg(recording.suffix().toUpper(), recording.suffix()));
        if (target.isEmpty())
            break;
        // 对话框里已经问过用户要不要替换。
        QFile::remove(target);
    }
    if (recording.suffix() == kTrimmableSuffix && !target.isEmpty())
        kLast.save(target);
    return target;
}

QString lastRecording()
{
    const QString path = kLast.saved().value_or(QString());
    return QFile::exists(path) ? path : QString();
}

QString saveTrimmedRecording(const QString &path, const QString &trimmed)
{
    const QFileInfo original(path);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString name = tr("save.recording.trimmed").arg(original.completeBaseName(), stamp);
    QString target;
    for (int number = 1; target.isEmpty() || QFile::exists(target); ++number) {
        const QString suffix = number == 1 ? QString() : QStringLiteral(" %1").arg(number);
        target = original.dir().filePath(name + suffix + u'.' + kTrimmableSuffix);
    }
    if (!QFile::rename(trimmed, target)) {
        QFile::remove(trimmed);
        return {};
    }
    return target;
}

} // namespace stasis::output
