#include "platform/windows/screen_renderer.h"

#include <dxgi1_4.h>

#include <vulkan/vulkan_win32.h>

#include <algorithm>
#include <functional>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

using winrt::check_hresult;

namespace crt
{

    namespace
    {

        // The compiled shader beside the program.
        std::vector<char> loadShader( const char* entry )
        {
            wchar_t exe[MAX_PATH];
            GetModuleFileNameW( nullptr, exe, MAX_PATH );
            std::ifstream file( std::filesystem::path( exe ).parent_path() / L"shaders" / ( std::string( entry ) + ".spv" ), std::ios::binary );
            if ( !file )
            {
                throw winrt::hresult_error( HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND ), L"Missing compiled shader" );
            }
            return { std::istreambuf_iterator<char>( file ), {} };
        }

        // The panorama beside the program.
        crt::HdrImage loadRoom()
        {
            wchar_t exe[MAX_PATH];
            GetModuleFileNameW( nullptr, exe, MAX_PATH );
            std::ifstream file( std::filesystem::path( exe ).parent_path() / L"room" / L"lythwood_room_1k.hdr", std::ios::binary );
            std::optional<crt::HdrImage> image = crt::readHdr( file );
            if ( !image )
            {
                throw winrt::hresult_error( HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND ), L"Missing or unreadable room picture" );
            }
            return std::move( *image );
        }

    } // namespace

    void Renderer::initDevice()
    {
        check_hresult( D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                          m_device.put(), nullptr, m_context.put() ) );
        // Textures can only be shared on one graphics card, so Vulkan takes the one Direct3D is on.
        winrt::com_ptr<IDXGIAdapter> adapter;
        check_hresult( m_device.as<IDXGIDevice>()->GetAdapter( adapter.put() ) );
        DXGI_ADAPTER_DESC card{};
        check_hresult( adapter->GetDesc( &card ) );
        const char* sharing[]{ VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME };
        m_vulkan.m_gpu = createVulkanDevice( reinterpret_cast<const std::uint8_t*>( &card.AdapterLuid ), sharing );

        m_fence.create( m_device.get(), m_vulkan.m_gpu );
        m_commands.create( m_vulkan.m_gpu );
        m_timer.create( m_vulkan.m_gpu, std::uint32_t( crt::kStages ) );
        VkCommandBuffer commands = m_commands.begin();
        m_tube.create( m_vulkan.m_gpu, commands, loadShader, loadRoom() );
        m_ui.create( m_vulkan.m_gpu, commands, loadShader );
        m_commands.submit();
        m_commands.wait();
    }

    void Renderer::attachWindow( HWND hwnd )
    {
        m_presenter.attach( m_device.get(), hwnd );
        sizeOutput();
    }

    void Renderer::resize( UINT width, UINT height )
    {
        m_presenter.resize( width, height );
        sizeOutput();
    }

    void Renderer::setSurround( bool lit, const RECT& picture )
    {
        m_surroundLit = false;
        RECT around{};
        if ( lit && m_surroundWindow && GetWindowRect( m_surroundWindow, &around ) && around.right > around.left && around.bottom > around.top &&
             picture.right > picture.left && picture.bottom > picture.top )
        {
            if ( !m_surroundPresenter.width() )
            {
                m_surroundPresenter.attachStretched( m_device.get(), m_surroundWindow, kSurroundShrink );
            }
            const UINT width  = ( around.right - around.left + kSurroundShrink - 1 ) / kSurroundShrink;
            const UINT height = ( around.bottom - around.top + kSurroundShrink - 1 ) / kSurroundShrink;
            m_surroundPresenter.resize( width, height );
            if ( width != m_surroundOutput.width() || height != m_surroundOutput.height() )
            {
                m_commands.wait();
                m_surroundOutput.create( m_device.get(), m_vulkan.m_gpu, width, height, VK_FORMAT_B8G8R8A8_SRGB );
            }
            const float across   = float( picture.right - picture.left );
            const float down     = float( picture.bottom - picture.top );
            m_surroundPlace[0]   = float( around.left - picture.left ) / across;
            m_surroundPlace[1]   = float( around.top - picture.top ) / down;
            m_surroundPlace[2]   = float( kSurroundShrink ) / across;
            m_surroundPlace[3]   = float( kSurroundShrink ) / down;
            m_surroundLit        = true;
        }
        if ( !m_surroundLit )
        {
            m_surroundPresenter.show( false );
        }
    }

    void Renderer::sizeOutput()
    {
        if ( m_presenter.width() != m_output.width() || m_presenter.height() != m_output.height() )
        {
            m_commands.wait();
            m_output.create( m_device.get(), m_vulkan.m_gpu, m_presenter.width(), m_presenter.height(), VK_FORMAT_B8G8R8A8_SRGB );
        }
    }

    UINT Renderer::lastPresentId()
    {
        return m_presenter.lastPresentId();
    }

    bool Renderer::shownFrame( UINT& presentId, long long& qpc )
    {
        return m_presenter.shownFrame( presentId, qpc );
    }

    void Renderer::setSource( ID3D11Texture2D* frame )
    {
        D3D11_TEXTURE2D_DESC desc;
        frame->GetDesc( &desc );
        if ( desc.Width != m_source.width() || desc.Height != m_source.height() )
        {
            m_commands.wait();
            m_source.create( m_device.get(), m_vulkan.m_gpu, desc.Width, desc.Height, VK_FORMAT_B8G8R8A8_UNORM );
        }
        m_context->CopyResource( m_source.texture(), frame );
    }

    void Renderer::setSourcePixels( const std::vector<std::uint8_t>& bgra, UINT width, UINT height )
    {
        D3D11_TEXTURE2D_DESC   desc{ width, height, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        D3D11_SUBRESOURCE_DATA data{ bgra.data(), width * 4, 0 };
        winrt::com_ptr<ID3D11Texture2D> texture;
        check_hresult( m_device->CreateTexture2D( &desc, &data, texture.put() ) );
        setSource( texture.get() );
    }

    double Renderer::videoMemoryBytes()
    {
        winrt::com_ptr<IDXGIAdapter> adapter;
        check_hresult( m_device.as<IDXGIDevice>()->GetAdapter( adapter.put() ) );
        DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
        check_hresult( adapter.as<IDXGIAdapter3>()->QueryVideoMemoryInfo( 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory ) );
        return double( memory.CurrentUsage );
    }

    bool Renderer::readyForFrame()
    {
        return m_source.view() && m_presenter.ready();
    }

    void Renderer::upload( GpuImage& image, const std::vector<std::uint8_t>& bgra, UINT width, UINT height )
    {
        VkCommandBuffer commands = m_commands.begin();
        GpuBuffer       pixels;
        pixels.create( m_vulkan.m_gpu, bgra.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT );
        std::memcpy( pixels.data(), bgra.data(), bgra.size() );
        image.create( m_vulkan.m_gpu, commands, width, height, VK_FORMAT_B8G8R8A8_UNORM );
        image.copyFrom( commands, pixels.buffer() );
        m_commands.submit();
        m_commands.wait();
    }

    void Renderer::setCard( const std::vector<std::uint8_t>& bgra, UINT width, UINT height )
    {
        upload( m_card, bgra, width, height );
    }

    void Renderer::setCaption( const std::vector<std::uint8_t>& bgra, UINT width, UINT height )
    {
        upload( m_caption, bgra, width, height );
    }

    void Renderer::setChart( const std::vector<std::uint8_t>& bgra, UINT width, UINT height )
    {
        if ( bgra.empty() )
        {
            m_commands.wait();
            m_chart.reset();
            return;
        }
        upload( m_chart, bgra, width, height );
    }

    void Renderer::setLabel( const std::wstring& name, const std::vector<std::uint8_t>& bgra, UINT width, UINT height )
    {
        upload( m_label, bgra, width, height );
        m_labelName = name;
    }

    void Renderer::render( VkCommandBuffer commands, VkImageView output, VkFormat format, std::uint32_t width, std::uint32_t height, const View& view, const crt::Tube& tube, const crt::Settings& settings, GpuTimer* timer,
                           const TubeTargets* surround )
    {
        const bool  card = view.m_card && m_card.view();
        TubeTargets targets;
        targets.m_picture       = card ? m_card.view() : m_source.view();
        targets.m_pictureLinear = card ? m_card.decodedView() : m_source.decodedView();
        targets.m_pictureWidth  = card ? float( m_card.width() ) : sourceWidth();
        targets.m_pictureHeight = card ? float( m_card.height() ) : sourceHeight();
        targets.m_lettering     = view.m_caption ? m_caption.view() : VK_NULL_HANDLE;
        targets.m_output        = output;
        targets.m_format        = format;
        targets.m_width         = width;
        targets.m_height        = height;
        targets.m_timer         = timer;
        if ( surround && settings.m_screenGlow && settings.m_enabled )
        {
            targets.m_surround       = surround->m_surround;
            targets.m_surroundWidth  = surround->m_surroundWidth;
            targets.m_surroundHeight = surround->m_surroundHeight;
            std::copy_n( surround->m_surroundPlace, 4, targets.m_surroundPlace );
        }

        m_tube.render( commands, targets, view, tube, settings );
        m_ui.draw( commands, view, m_label.view(), m_chart.view(), output, format, width, height );

        if ( timer )
        {
            timer->mark( commands, std::uint32_t( crt::Stage::Overlay ) );
        }
    }

    void Renderer::draw( const View& view, const crt::Tube& tube, const crt::Settings& settings )
    {
        if ( !m_source.view() )
        {
            return;
        }

        using Clock             = std::chrono::steady_clock;
        Clock::time_point since = Clock::now();
        m_drawTimes             = {};

        const std::function<void( CpuStage )> lap = [&]( CpuStage stage )
        {
            const Clock::time_point now       = Clock::now();
            m_drawTimes[std::size_t( stage )] = std::chrono::duration<double, std::milli>( now - since ).count();
            since                             = now;
        };

        VkCommandBuffer commands = m_commands.begin();
        lap( CpuStage::Wait );
        collectTimes(); // the frame before has run by now
        GpuTimer* timer = view.m_readout ? &m_timer : nullptr;
        if ( timer )
        {
            timer->start( commands );
        }

        m_source.acquire( commands );
        m_output.acquire( commands );
        const bool  lit = m_surroundLit && settings.m_screenGlow && settings.m_enabled;
        TubeTargets surround;
        if ( lit )
        {
            m_surroundOutput.acquire( commands );
            surround.m_surround       = m_surroundOutput.view();
            surround.m_surroundWidth  = m_surroundOutput.width();
            surround.m_surroundHeight = m_surroundOutput.height();
            std::copy_n( m_surroundPlace, 4, surround.m_surroundPlace );
        }
        render( commands, m_output.view(), VK_FORMAT_B8G8R8A8_SRGB, m_output.width(), m_output.height(), view, tube, settings, timer,
                lit ? &surround : nullptr );
        if ( lit )
        {
            m_surroundOutput.release( commands );
        }
        m_output.release( commands );
        m_source.release( commands );

        lap( CpuStage::Record );
        m_fence.run( m_commands );
        lap( CpuStage::Submit );
        if ( lit )
        {
            m_surroundPresenter.present( m_surroundOutput.texture() );
        }
        m_surroundPresenter.show( lit );
        m_presenter.present( m_output.texture() );
        lap( CpuStage::Present );
    }

    std::vector<std::uint8_t> Renderer::drawImage( UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings, double& gpuMs, bool once,
                                                   SurroundShot* surround )
    {
        // A reference render keeps each channel as a float, so that nothing is rounded or clipped.
        const std::size_t   bytes   = view.m_linear ? 16 : 4;
        const VkFormat      format  = view.m_linear ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_B8G8R8A8_SRGB;
        const VulkanDevice& gpu     = m_vulkan.m_gpu;
        const int           kWarmUp = once ? 0 : 5;
        const int           kTimed  = once ? 1 : 60;

        VkQueryPoolCreateInfo queries{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2 };
        VkQueryPool           clock;
        check( vkCreateQueryPool( gpu.m_device, &queries, nullptr, &clock ), "creating a timer" );

        GpuImage  image;
        GpuBuffer read;
        read.create( gpu, std::size_t( width ) * height * bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT );
        VkCommandBuffer commands = m_commands.begin();
        image.create( gpu, commands, width, height, format );
        GpuImage    around;
        GpuBuffer   aroundRead;
        TubeTargets lit;
        if ( surround )
        {
            around.create( gpu, commands, surround->m_width, surround->m_height, VK_FORMAT_B8G8R8A8_SRGB );
            aroundRead.create( gpu, std::size_t( surround->m_width ) * surround->m_height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT );
            lit.m_surround       = around.view();
            lit.m_surroundWidth  = surround->m_width;
            lit.m_surroundHeight = surround->m_height;
            std::copy_n( surround->m_place, 4, lit.m_surroundPlace );
        }
        m_source.acquire( commands );
        for ( int i = 0; i < kWarmUp; ++i )
        {
            render( commands, image.view(), format, width, height, view, tube, settings, nullptr, surround ? &lit : nullptr );
        }
        vkCmdResetQueryPool( commands, clock, 0, 2 );
        vkCmdWriteTimestamp( commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, clock, 0 );
        for ( int i = 0; i < kTimed; ++i )
        {
            render( commands, image.view(), format, width, height, view, tube, settings, nullptr, surround ? &lit : nullptr );
        }
        vkCmdWriteTimestamp( commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, clock, 1 );
        m_source.release( commands );
        image.copyTo( commands, read.buffer() );
        if ( surround )
        {
            around.copyTo( commands, aroundRead.buffer() );
        }
        m_fence.run( m_commands );
        m_commands.wait();

        std::uint64_t ticks[2]{};
        check(
            vkGetQueryPoolResults( gpu.m_device, clock, 0, 2, sizeof( ticks ), ticks, sizeof( ticks[0] ), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT ),
            "reading the timer" );
        vkDestroyQueryPool( gpu.m_device, clock, nullptr );
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties( gpu.m_physical, &properties );
        gpuMs = double( ticks[1] - ticks[0] ) * properties.limits.timestampPeriod * 1e-6 / kTimed;

        if ( surround )
        {
            const std::uint8_t* glow = static_cast<const std::uint8_t*>( aroundRead.data() );
            surround->m_bgra.assign( glow, glow + std::size_t( surround->m_width ) * surround->m_height * 4 );
        }

        const std::uint8_t* pixels = static_cast<const std::uint8_t*>( read.data() );
        return { pixels, pixels + std::size_t( width ) * height * bytes };
    }

    void Renderer::collectTimes()
    {
        if ( m_timer.read( m_times.m_ms ) )
        {
            ++m_times.m_frames;
        }
    }

    crt::StageTimes Renderer::takeStageTimes()
    {
        m_commands.wait();
        collectTimes();
        crt::StageTimes mean = m_times;
        for ( double& ms : mean.m_ms )
        {
            ms /= std::max( mean.m_frames, 1 );
        }
        m_times = {};
        return mean;
    }

    crt::StageTimes Renderer::timeStages( UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings )
    {
        constexpr int kWarmUp = 5;
        constexpr int kTimed  = 60;
        takeStageTimes(); // start from nothing
        GpuImage image;
        for ( int i = 0; i < kWarmUp + kTimed; ++i )
        {
            VkCommandBuffer commands = m_commands.begin();
            if ( i == 0 )
            {
                image.create( m_vulkan.m_gpu, commands, width, height, VK_FORMAT_B8G8R8A8_SRGB );
            }
            GpuTimer* timer = i < kWarmUp ? nullptr : &m_timer;
            if ( timer )
            {
                timer->start( commands );
            }
            m_source.acquire( commands );
            render( commands, image.view(), VK_FORMAT_B8G8R8A8_SRGB, width, height, view, tube, settings, timer );
            m_source.release( commands );
            m_fence.run( m_commands );
            m_commands.wait();
            collectTimes();
        }
        return takeStageTimes();
    }

    crt::PixelGrid Renderer::pixelGrid( RECT region )
    {
        if ( !m_source.view() || region.left < 0 || region.top < 0 || region.right > LONG( m_source.width() ) || region.bottom > LONG( m_source.height() ) ||
             region.right <= region.left || region.bottom <= region.top )
        {
            return {};
        }
        D3D11_TEXTURE2D_DESC desc;
        m_source.texture()->GetDesc( &desc );
        desc.MiscFlags      = 0;
        desc.Width          = region.right - region.left;
        desc.Height         = region.bottom - region.top;
        desc.Usage          = D3D11_USAGE_STAGING;
        desc.BindFlags      = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        winrt::com_ptr<ID3D11Texture2D> staging;
        check_hresult( m_device->CreateTexture2D( &desc, nullptr, staging.put() ) );
        D3D11_BOX box{ UINT( region.left ), UINT( region.top ), 0, UINT( region.right ), UINT( region.bottom ), 1 };
        m_context->CopySubresourceRegion( staging.get(), 0, 0, 0, 0, m_source.texture(), 0, &box );
        D3D11_MAPPED_SUBRESOURCE mapped;
        check_hresult( m_context->Map( staging.get(), 0, D3D11_MAP_READ, 0, &mapped ) );
        const crt::PixelGrid grid =
            crt::findPixelGrid( static_cast<const std::uint8_t*>( mapped.pData ), int( desc.Width ), int( desc.Height ), int( mapped.RowPitch ) );
        m_context->Unmap( staging.get(), 0 );
        return grid;
    }

    double Renderer::magentaFraction( RECT region )
    {
        if ( !m_source.view() )
        {
            return -1.0;
        }
        region.left   = std::max( region.left, LONG( 0 ) );
        region.top    = std::max( region.top, LONG( 0 ) );
        region.right  = std::min( region.right, LONG( m_source.width() ) );
        region.bottom = std::min( region.bottom, LONG( m_source.height() ) );
        if ( region.right <= region.left || region.bottom <= region.top )
        {
            return -1.0;
        }

        D3D11_TEXTURE2D_DESC desc;
        m_source.texture()->GetDesc( &desc );
        desc.MiscFlags      = 0;
        desc.Width          = region.right - region.left;
        desc.Height         = region.bottom - region.top;
        desc.Usage          = D3D11_USAGE_STAGING;
        desc.BindFlags      = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        winrt::com_ptr<ID3D11Texture2D> staging;
        check_hresult( m_device->CreateTexture2D( &desc, nullptr, staging.put() ) );

        D3D11_BOX box{ UINT( region.left ), UINT( region.top ), 0, UINT( region.right ), UINT( region.bottom ), 1 };
        m_context->CopySubresourceRegion( staging.get(), 0, 0, 0, 0, m_source.texture(), 0, &box );

        D3D11_MAPPED_SUBRESOURCE mapped;
        check_hresult( m_context->Map( staging.get(), 0, D3D11_MAP_READ, 0, &mapped ) );
        size_t matches = 0;
        for ( UINT y = 0; y < desc.Height; ++y )
        {
            const unsigned char* row = static_cast<const unsigned char*>( mapped.pData ) + y * mapped.RowPitch;
            for ( UINT x = 0; x < desc.Width; ++x )
            {
                const unsigned char* bgra = row + x * 4;
                // Loose thresholds allow for night light and colour management.
                if ( bgra[0] > 200 && bgra[1] < 55 && bgra[2] > 200 )
                {
                    ++matches;
                }
            }
        }
        m_context->Unmap( staging.get(), 0 );
        return double( matches ) / ( double( desc.Width ) * desc.Height );
    }

} // namespace crt
