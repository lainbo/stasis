#pragma once

#include "support/Fakes.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>

// 大小正好是 200，收到的字节数是百分比的两倍。
inline const QByteArray kPackage = QByteArray("新版本的安装包").leftJustified(200, '.');

// 清单里的平台名和安装包文件名在版本号后面的部分，这个系统的和另一个系统的。
#ifdef Q_OS_WIN
inline const QString kPlatform = "windows";
inline const QString kForeignPlatform = "macos";
inline const QString kPackageEnding = "-Setup.exe";
inline const QString kForeignPackageEnding = ".dmg";
#else
inline const QString kPlatform = "macos";
inline const QString kForeignPlatform = "windows";
inline const QString kPackageEnding = ".dmg";
inline const QString kForeignPackageEnding = "-Setup.exe";
#endif

// 发布在 GitHub Release 里的更新清单 latest.json。
inline platform::HttpResponse latestRelease(const QString &version, const QString &notes = {},
                                            const QStringList &platforms = {kForeignPlatform, kPlatform})
{
    const QString sha256 = QString::fromLatin1(QCryptographicHash::hash(kPackage, QCryptographicHash::Sha256).toHex());
    QJsonObject packages;
    for (const QString &platform : platforms) {
        const QString ending = platform == kPlatform ? kPackageEnding : kForeignPackageEnding;
        const QString name = "Stasis-" + version + ending;
        packages.insert(platform,
                        QJsonObject{
                            {"url", "https://github.com/lainbo/stasis/releases/download/v" + version + "/" + name},
                            {"size", kPackage.size()},
                            {"sha256", sha256},
                        });
    }
    const QJsonObject manifest{{"version", version}, {"notes", notes}, {"packages", packages}};
    return {.status = 200, .body = QJsonDocument(manifest).toJson()};
}
