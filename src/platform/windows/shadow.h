//! The shadow that carries the black around the tube out onto the desktop: a click-through window
//! under the output, clear where the output is, fading with the distance from the curved picture.
#ifndef CRTME_PLATFORM_WINDOWS_SHADOW_H
#define CRTME_PLATFORM_WINDOWS_SHADOW_H
#include <windows.h>

#include <array>

#include "core/glass.h"

namespace crt
{

    class Shadow
    {
      public:
        void create( HINSTANCE instance );
        //! Keeps the shadow under the output, or hides it. Cheap when nothing has changed.
        void follow( HWND output, const crt::Tube& tube, bool curved, bool wanted );
        HWND hwnd() const
        {
            return m_hwnd;
        }

      private:
        HWND                 m_hwnd = nullptr;
        std::array<float, 10> m_shape{}; //!< what the picture in the window was drawn for
        RECT                 m_at{};
    };

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_SHADOW_H
