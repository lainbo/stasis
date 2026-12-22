#include "platform/FontNames.h"

#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

namespace stasis::platform {

QString localizedFontFamily(const QString &family)
{
    NSDictionary *attributes = @{(id)kCTFontFamilyNameAttribute : family.toNSString()};
    const id descriptor = CFBridgingRelease(CTFontDescriptorCreateWithAttributes((__bridge CFDictionaryRef)attributes));
    NSString *name = CFBridgingRelease(CTFontDescriptorCopyLocalizedAttribute((__bridge CTFontDescriptorRef)descriptor,
                                                                              kCTFontFamilyNameAttribute, nullptr));
    return name ? QString::fromNSString(name) : family;
}

} // namespace stasis::platform
