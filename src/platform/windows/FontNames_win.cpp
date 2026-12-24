#include "platform/FontNames.h"

#include <dwrite.h>
#include <winrt/base.h>

#include <array>
#include <string>

namespace stasis::platform {

namespace {

winrt::com_ptr<IDWriteFontCollection> systemFonts()
{
    winrt::com_ptr<IDWriteFactory> factory;
    winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                             reinterpret_cast<::IUnknown **>(factory.put())));
    winrt::com_ptr<IDWriteFontCollection> fonts;
    winrt::check_hresult(factory->GetSystemFontCollection(fonts.put()));
    return fonts;
}

} // namespace

QString localizedFontFamily(const QString &family)
{
    static const winrt::com_ptr<IDWriteFontCollection> fonts = systemFonts();
    UINT32 index = 0;
    BOOL exists = FALSE;
    fonts->FindFamilyName(qUtf16Printable(family), &index, &exists);
    if (!exists)
        return family;
    winrt::com_ptr<IDWriteFontFamily> found;
    winrt::com_ptr<IDWriteLocalizedStrings> names;
    winrt::check_hresult(fonts->GetFontFamily(index, found.put()));
    winrt::check_hresult(found->GetFamilyNames(names.put()));

    std::array<wchar_t, LOCALE_NAME_MAX_LENGTH> language{};
    LCIDToLocaleName(GetUserDefaultUILanguage(), language.data(), int(language.size()), 0);
    names->FindLocaleName(language.data(), &index, &exists);
    if (!exists)
        return family;
    UINT32 length = 0;
    names->GetStringLength(index, &length);
    std::wstring name(length + 1, L'\0');
    names->GetString(index, name.data(), length + 1);
    return QString::fromWCharArray(name.c_str());
}

} // namespace stasis::platform
