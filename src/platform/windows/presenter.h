#ifndef CRTME_PLATFORM_WINDOWS_PRESENTER_H
#define CRTME_PLATFORM_WINDOWS_PRESENTER_H
//! Puts finished frames on the see-through window: a swap chain shown through DirectComposition.
#include <windows.h>
#include <d2d1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_4.h>
#include <winrt/base.h>

namespace crt
{

    class Presenter
    {
      public:
        void attach( ID3D11Device* device, HWND window );
        void resize( UINT width, UINT height );
        //! As attach, for a window shown something soft: the frames are a fraction of its size, stretched
        //! smoothly over it, and are never waited for. Then size() and resize() go by the frames.
        void attachStretched( ID3D11Device* device, HWND window, UINT shrink );
        //! Puts the last frame on the window, or takes it off.
        void show( bool shown );
        //! Whether the screen can take another frame. A true result must be followed by present().
        bool ready();
        //! Shows a finished frame, a texture of the window's size and format.
        void present( ID3D11Texture2D* frame );
        //! For the benchmark: which present was made last, and when one reached the screen.
        UINT lastPresentId();
        bool shownFrame( UINT& presentId, long long& qpc );

        UINT width() const
        {
            return m_width;
        }
        UINT height() const
        {
            return m_height;
        }

      private:
        winrt::com_ptr<ID3D11Device>        m_device;
        winrt::com_ptr<IDXGISwapChain1>     m_swapChain;
        HANDLE                              m_frameSlot = nullptr; //!< signalled when a frame may be queued
        winrt::com_ptr<IDCompositionDevice> m_composition;
        winrt::com_ptr<IDCompositionTarget> m_target;
        winrt::com_ptr<IDCompositionVisual> m_visual;
        UINT                                m_width  = 0;
        UINT                                m_height = 0;
        UINT                                m_shrink = 1; //!< the window's pixels to one of a frame's, each way
        bool                                m_shown  = true;
    };

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_PRESENTER_H
