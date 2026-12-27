#ifndef CRTME_PLATFORM_WINDOWS_CAPTURE_H
#define CRTME_PLATFORM_WINDOWS_CAPTURE_H
#include <windows.h>
#include <d3d11.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

namespace crt
{

    class Renderer;

    //! Windows.Graphics.Capture of one monitor.
    class MonitorCapture
    {
      public:
        MonitorCapture()                                   = default;
        MonitorCapture( const MonitorCapture& )            = delete;
        MonitorCapture& operator=( const MonitorCapture& ) = delete;
        ~MonitorCapture();

        //! frameEvent is signalled whenever a new frame is waiting.
        void start( HMONITOR monitor, ID3D11Device* device, HANDLE frameEvent );
        void stop();
        bool running() const
        {
            return m_pool != nullptr;
        }
        //! Hands the newest waiting frame to the renderer.
        bool poll( Renderer& renderer );
        //! When Windows composed the frame last handed over, in seconds on the performance counter.
        double frameTime() const
        {
            return m_frameTime;
        }

      private:
        winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice m_device{ nullptr };
        winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool  m_pool{ nullptr };
        winrt::Windows::Graphics::Capture::GraphicsCaptureSession      m_session{ nullptr };
        winrt::Windows::Graphics::SizeInt32                            m_size{};
        double                                                         m_frameTime = 0;
    };

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_CAPTURE_H
