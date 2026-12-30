#include "platform/windows/presenter.h"

using winrt::check_hresult;

namespace crt
{

    void Presenter::attach( ID3D11Device* device, HWND hwnd )
    {
        m_device.copy_from( device );
        const winrt::com_ptr<IDXGIDevice1> dxgiDevice = m_device.as<IDXGIDevice1>();
        winrt::com_ptr<IDXGIAdapter> adapter;
        check_hresult( dxgiDevice->GetAdapter( adapter.put() ) );
        winrt::com_ptr<IDXGIFactory2> factory;
        check_hresult( adapter->GetParent( IID_PPV_ARGS( factory.put() ) ) );

        RECT client{};
        GetClientRect( hwnd, &client );
        m_width  = ( client.right + m_shrink - 1 ) / m_shrink;
        m_height = ( client.bottom + m_shrink - 1 ) / m_shrink;

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width            = m_width;
        desc.Height           = m_height;
        desc.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount      = 2;
        desc.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode        = DXGI_ALPHA_MODE_PREMULTIPLIED;
        // Lets drawing wait for the screen without blocking the message loop.
        desc.Flags = m_shrink == 1 ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0;
        check_hresult( factory->CreateSwapChainForComposition( m_device.get(), &desc, nullptr, m_swapChain.put() ) );

        if ( m_shrink == 1 )
        {
            const winrt::com_ptr<IDXGISwapChain2> waitable = m_swapChain.as<IDXGISwapChain2>();
            check_hresult( waitable->SetMaximumFrameLatency( 1 ) );
            m_frameSlot = waitable->GetFrameLatencyWaitableObject();
        }

        // DirectComposition lets a click-through (layered) window show a flip-model swap chain.
        check_hresult( DCompositionCreateDevice( dxgiDevice.get(), IID_PPV_ARGS( m_composition.put() ) ) );
        check_hresult( m_composition->CreateTargetForHwnd( hwnd, TRUE, m_target.put() ) );
        check_hresult( m_composition->CreateVisual( m_visual.put() ) );
        check_hresult( m_visual->SetContent( m_swapChain.get() ) );
        if ( m_shrink > 1 )
        {
            check_hresult( m_visual->SetBitmapInterpolationMode( DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR ) );
            check_hresult( m_visual->SetTransform( D2D1::Matrix3x2F::Scale( float( m_shrink ), float( m_shrink ) ) ) );
        }
        check_hresult( m_target->SetRoot( m_visual.get() ) );
        check_hresult( m_composition->Commit() );
    }

    void Presenter::attachStretched( ID3D11Device* device, HWND hwnd, UINT shrink )
    {
        m_shrink = shrink;
        attach( device, hwnd );
    }

    void Presenter::show( bool shown )
    {
        if ( !m_swapChain || shown == m_shown )
        {
            return;
        }
        m_shown = shown;
        check_hresult( m_visual->SetContent( shown ? m_swapChain.get() : nullptr ) );
        check_hresult( m_composition->Commit() );
    }

    void Presenter::resize( UINT width, UINT height )
    {
        if ( !m_swapChain || width == 0 || height == 0 || ( width == m_width && height == m_height ) )
        {
            return;
        }
        winrt::com_ptr<ID3D11DeviceContext> context;
        m_device->GetImmediateContext( context.put() );
        context->ClearState();
        check_hresult( m_swapChain->ResizeBuffers( 0, width, height, DXGI_FORMAT_UNKNOWN,
                                                   m_shrink == 1 ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0 ) );
        m_width  = width;
        m_height = height;
    }

    bool Presenter::ready()
    {
        // Checking first keeps the count of queued frames right: a slot taken must be used.
        return WaitForSingleObjectEx( m_frameSlot, 0, FALSE ) == WAIT_OBJECT_0;
    }

    void Presenter::present( ID3D11Texture2D* frame )
    {
        winrt::com_ptr<ID3D11Texture2D> back;
        check_hresult( m_swapChain->GetBuffer( 0, IID_PPV_ARGS( back.put() ) ) );
        winrt::com_ptr<ID3D11DeviceContext> context;
        m_device->GetImmediateContext( context.put() );
        context->CopyResource( back.get(), frame );
        // Interval 1: each frame has a screen refresh to itself, so the frame slot opens no more often
        // than the screen refreshes. Drawing any faster would only be work that is never seen.
        if ( m_shrink == 1 )
        {
            check_hresult( m_swapChain->Present( 1, 0 ) );
        }
        else if ( const HRESULT result = m_swapChain->Present( 0, DXGI_PRESENT_DO_NOT_WAIT ); result != DXGI_ERROR_WAS_STILL_DRAWING )
        { // a frame the screen is not ready for is dropped: the next is a field away
            check_hresult( result );
        }
    }

    UINT Presenter::lastPresentId()
    {
        UINT id = 0;
        m_swapChain->GetLastPresentCount( &id );
        return id;
    }

    bool Presenter::shownFrame( UINT& presentId, long long& qpc )
    {
        DXGI_FRAME_STATISTICS statistics{};
        if ( FAILED( m_swapChain->GetFrameStatistics( &statistics ) ) || !statistics.SyncQPCTime.QuadPart )
        {
            return false;
        }
        presentId = statistics.PresentCount;
        qpc       = statistics.SyncQPCTime.QuadPart;
        return true;
    }

} // namespace crt
