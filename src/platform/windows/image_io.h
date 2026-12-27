#ifndef CRTME_PLATFORM_WINDOWS_IMAGE_IO_H
#define CRTME_PLATFORM_WINDOWS_IMAGE_IO_H
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace crt
{

    struct Image
    {
        UINT                      m_width  = 0;
        UINT                      m_height = 0;
        std::vector<std::uint8_t> m_bgra;
    };

    //! COM must be initialised. Both throw winrt::hresult_error on failure.
    Image loadImage( const std::wstring& path );
    void  saveImage( const std::wstring& path, const Image& image ); //!< PNG

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_IMAGE_IO_H
