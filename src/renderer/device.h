#ifndef CRTME_RENDERER_DEVICE_H
#define CRTME_RENDERER_DEVICE_H

//! A device of the renderer's own, for programs that have none to lend it.
#include <cstdint>
#include <span>

#include "renderer/gpu.h"

namespace crt
{

    //! adapter: eight bytes naming the card to use (a Windows LUID), or null for the first that will do.
    //! extensions: what the caller needs of the device beyond the renderer's own.
    Gpu  createGpu( const std::uint8_t* adapter, std::span<const char* const> extensions );
    void destroyGpu( Gpu& gpu );

} // namespace crt

#endif // CRTME_RENDERER_DEVICE_H
