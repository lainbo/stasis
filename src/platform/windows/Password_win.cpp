#include "platform/Password.h"

#include <windows.h>

#include <wincred.h>

namespace stasis::platform {

QString savedPassword(const QString &name)
{
    CREDENTIALW *found = nullptr;
    if (!CredReadW(qUtf16Printable(name), CRED_TYPE_GENERIC, 0, &found))
        return {};
    const QString password =
        QString::fromUtf8(reinterpret_cast<const char *>(found->CredentialBlob), qsizetype(found->CredentialBlobSize));
    CredFree(found);
    return password;
}

QString savePassword(const QString &name, const QString &password)
{
    std::wstring target = name.toStdWString();
    QByteArray content = password.toUtf8();
    CREDENTIALW credential{
        .Type = CRED_TYPE_GENERIC,
        .TargetName = target.data(),
        .CredentialBlobSize = DWORD(content.size()),
        .CredentialBlob = reinterpret_cast<BYTE *>(content.data()),
        .Persist = CRED_PERSIST_LOCAL_MACHINE,
    };
    return CredWriteW(&credential, 0) ? QString() : qt_error_string();
}

void removePassword(const QString &name)
{
    CredDeleteW(qUtf16Printable(name), CRED_TYPE_GENERIC, 0);
}

} // namespace stasis::platform
