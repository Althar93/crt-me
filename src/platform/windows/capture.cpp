#include "platform/windows/capture.h"
#include "platform/windows/screen_renderer.h"

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

using namespace winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
using winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;

namespace crt
{

    MonitorCapture::~MonitorCapture()
    {
        stop();
    }

    void MonitorCapture::start( HMONITOR monitor, ID3D11Device* device, HANDLE frameEvent )
    {
        stop();

        winrt::com_ptr<IDXGIDevice> dxgi;
        winrt::check_hresult( device->QueryInterface( IID_PPV_ARGS( dxgi.put() ) ) );
        winrt::com_ptr<::IInspectable> inspectable;
        winrt::check_hresult( CreateDirect3D11DeviceFromDXGIDevice( dxgi.get(), inspectable.put() ) );
        m_device = inspectable.as<IDirect3DDevice>();

        winrt::com_ptr<IGraphicsCaptureItemInterop> interop = winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        GraphicsCaptureItem item{ nullptr };
        winrt::check_hresult( interop->CreateForMonitor( monitor, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi( item ) ) );

        m_size = item.Size();
        m_pool = Direct3D11CaptureFramePool::CreateFreeThreaded( m_device, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, m_size );
        m_pool.FrameArrived( [frameEvent]( const Direct3D11CaptureFramePool&, const winrt::Windows::Foundation::IInspectable& ) { SetEvent( frameEvent ); } );
        m_session = m_pool.CreateCaptureSession( item );

        // The real cursor is drawn above the overlay, so capturing it too would show two.
        m_session.IsCursorCaptureEnabled( false );
        try
        {
            m_session.IsBorderRequired( false );
        }
        catch ( const winrt::hresult_error& )
        {
            // Older Windows keeps the yellow border.
        }
        // Without this Windows hands over only about 36 frames a second of a 60 Hz screen.
        try
        {
            m_session.MinUpdateInterval( std::chrono::milliseconds( 1 ) );
        }
        catch ( const winrt::hresult_error& )
        {
            // Older Windows has no such setting.
        }
        m_session.StartCapture();
    }

    void MonitorCapture::stop()
    {
        if ( m_session )
        {
            m_session.Close();
        }
        if ( m_pool )
        {
            m_pool.Close();
        }
        m_session = nullptr;
        m_pool    = nullptr;
    }

    bool MonitorCapture::poll( Renderer& renderer )
    {
        if ( !m_pool )
        {
            return false;
        }

        Direct3D11CaptureFrame newest{ nullptr };
        while ( Direct3D11CaptureFrame frame = m_pool.TryGetNextFrame() )
        {
            newest = frame;
        }
        if ( !newest )
        {
            return false;
        }

        winrt::com_ptr<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access =
            newest.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        winrt::com_ptr<ID3D11Texture2D> texture;
        winrt::check_hresult( access->GetInterface( IID_PPV_ARGS( texture.put() ) ) );
        renderer.setSource( texture.get() );
        m_frameTime = double( newest.SystemRelativeTime().count() ) * 1e-7;

        const winrt::Windows::Graphics::SizeInt32 size = newest.ContentSize();
        if ( size.Width != m_size.Width || size.Height != m_size.Height )
        {
            m_size = size;
            newest = nullptr;
            m_pool.Recreate( m_device, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, m_size );
        }
        return true;
    }

} // namespace crt
