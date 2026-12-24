#include "platform/ContentDetection.h"

#import <Foundation/Foundation.h>

namespace stasis::platform {

QList<TextRange> findContacts(const QString &text)
{
    QList<TextRange> contacts;
    @autoreleasepool {
        NSString *string = text.toNSString();
        NSDataDetector *detector =
            [NSDataDetector dataDetectorWithTypes:NSTextCheckingTypePhoneNumber | NSTextCheckingTypeAddress error:nil];
        for (NSTextCheckingResult *match in [detector matchesInString:string
                                                              options:0
                                                                range:NSMakeRange(0, string.length)])
            contacts.append({qsizetype(match.range.location), qsizetype(match.range.length)});
    }
    return contacts;
}

} // namespace stasis::platform
