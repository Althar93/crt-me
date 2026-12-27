//! Text is held wide in memory; files hold it as UTF-8.
#ifndef CRTME_CORE_TEXT_H
#define CRTME_CORE_TEXT_H

#include <filesystem>
#include <string>

namespace crt
{

    //! The standard library's paths do the conversion, whatever size wchar_t is.
    inline std::wstring wide( const std::string& utf8 )
    {
        return std::filesystem::path( std::u8string( utf8.begin(), utf8.end() ) ).wstring();
    }

    inline std::string narrow( const std::wstring& text )
    {
        const std::u8string utf8 = std::filesystem::path( text ).u8string();
        return std::string( utf8.begin(), utf8.end() );
    }

} // namespace crt

#endif // CRTME_CORE_TEXT_H
