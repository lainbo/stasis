#include "platform/Password.h"

#import <Foundation/Foundation.h>
#import <Security/Security.h>

namespace stasis::platform {

namespace {

NSMutableDictionary *itemNamed(const QString &name)
{
    return [@{
        (__bridge id)kSecClass : (__bridge id)kSecClassGenericPassword,
        (__bridge id)kSecAttrService : name.toNSString(),
    } mutableCopy];
}

} // namespace

QString savedPassword(const QString &name)
{
    NSMutableDictionary *query = itemNamed(name);
    query[(__bridge id)kSecReturnData] = @YES;
    CFTypeRef found = nullptr;
    SecItemCopyMatching((__bridge CFDictionaryRef)query, &found);
    return QString::fromUtf8(QByteArray::fromNSData((__bridge_transfer NSData *)found));
}

QString savePassword(const QString &name, const QString &password)
{
    removePassword(name);
    NSMutableDictionary *item = itemNamed(name);
    item[(__bridge id)kSecValueData] = password.toUtf8().toNSData();
    const OSStatus status = SecItemAdd((__bridge CFDictionaryRef)item, nullptr);
    if (status == errSecSuccess)
        return {};
    return QString::fromNSString((__bridge_transfer NSString *)SecCopyErrorMessageString(status, nullptr));
}

void removePassword(const QString &name)
{
    SecItemDelete((__bridge CFDictionaryRef)itemNamed(name));
}

} // namespace stasis::platform
