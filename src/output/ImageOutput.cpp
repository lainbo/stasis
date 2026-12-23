#include "output/ImageOutput.h"

#include "output/SaveDialog.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>

namespace stasis::output {

namespace {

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
    const QString fileName = QDateTime::currentDateTime().toString(tr("'截图 'yyyy-MM-dd HH.mm.ss'.png'"));
    const QString path = askSavePath(tr("保存截图"), fileName, tr("PNG 图片 (*.png)"));
    if (path.isEmpty())
        return;

    QImageWriter writer(path, "png");
    if (!writer.write(image))
        showSaveError(tr("无法保存截图"), path);
}

} // namespace stasis::output
