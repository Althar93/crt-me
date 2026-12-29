#include "platform/windows/bridge.h"

#include <vulkan/vulkan_win32.h>

using winrt::check_hresult;

namespace crt
{

    void SharedTexture::create( ID3D11Device* device, const VulkanDevice& gpu, std::uint32_t width, std::uint32_t height, VkFormat format )
    {
        reset();
        m_device = gpu.m_device;
        m_family = gpu.m_family;
        m_width  = width;
        m_height = height;

        D3D11_TEXTURE2D_DESC desc{ width,
                                   height,
                                   1,
                                   1,
                                   format == VK_FORMAT_B8G8R8A8_SRGB ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_B8G8R8A8_UNORM,
                                   { 1, 0 },
                                   D3D11_USAGE_DEFAULT,
                                   D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET,
                                   0,
                                   D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE };
        check_hresult( device->CreateTexture2D( &desc, nullptr, m_texture.put() ) );
        HANDLE handle = nullptr;
        check_hresult(
            m_texture.as<IDXGIResource1>()->CreateSharedHandle( nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handle ) );
        const winrt::handle closing{ handle }; // the import does not take the handle over

        constexpr VkExternalMemoryHandleTypeFlagBits kind = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
        VkExternalMemoryImageCreateInfo external{ VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, nullptr, kind };
        VkImageCreateInfo               info{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &external };
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format    = format;
        // A source in bytes is also read as sRGB, through a second view of another format.
        const bool decodable = format == VK_FORMAT_B8G8R8A8_UNORM;
        info.flags           = decodable ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0;
        info.extent    = { width, height, 1 };
        info.mipLevels = info.arrayLayers = 1;
        info.samples                      = VK_SAMPLE_COUNT_1_BIT;
        info.usage                        = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        check( vkCreateImage( m_device, &info, nullptr, &m_image ), "creating a shared image" );

        const PFN_vkGetMemoryWin32HandlePropertiesKHR properties =
            reinterpret_cast<PFN_vkGetMemoryWin32HandlePropertiesKHR>( vkGetDeviceProcAddr( m_device, "vkGetMemoryWin32HandlePropertiesKHR" ) );
        VkMemoryWin32HandlePropertiesKHR allowed{ VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR };
        check( properties( m_device, kind, handle, &allowed ), "looking at a shared texture" );
        VkMemoryRequirements wanted;
        vkGetImageMemoryRequirements( m_device, m_image, &wanted );
        VkMemoryDedicatedAllocateInfo    dedicated{ VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, m_image };
        VkImportMemoryWin32HandleInfoKHR import{ VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR, &dedicated, kind, handle };
        VkMemoryAllocateInfo             allocate{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &import, wanted.size,
                                                   memoryType( gpu, wanted.memoryTypeBits & allowed.memoryTypeBits, 0 ) };
        check( vkAllocateMemory( m_device, &allocate, nullptr, &m_memory ), "sharing a texture" );
        check( vkBindImageMemory( m_device, m_image, m_memory, 0 ), "binding a shared texture" );

        VkImageViewCreateInfo view{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        view.image            = m_image;
        view.viewType         = VK_IMAGE_VIEW_TYPE_2D;
        view.format           = info.format;
        view.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        check( vkCreateImageView( m_device, &view, nullptr, &m_view ), "viewing a shared image" );
        if ( decodable )
        {
            view.format = VK_FORMAT_B8G8R8A8_SRGB;
            check( vkCreateImageView( m_device, &view, nullptr, &m_decodedView ), "viewing a shared image" );
        }
    }

    void SharedTexture::reset()
    {
        if ( m_device )
        {
            vkDestroyImageView( m_device, m_view, nullptr );
            vkDestroyImageView( m_device, m_decodedView, nullptr );
            vkDestroyImage( m_device, m_image, nullptr );
            vkFreeMemory( m_device, m_memory, nullptr );
        }
        m_device  = VK_NULL_HANDLE;
        m_image   = VK_NULL_HANDLE;
        m_memory  = VK_NULL_HANDLE;
        m_view    = VK_NULL_HANDLE;
        m_decodedView = VK_NULL_HANDLE;
        m_texture = nullptr;
        m_width = m_height = 0;
    }

    void SharedTexture::transfer( VkCommandBuffer commands, bool toVulkan ) const
    {
        if ( !m_image )
        {
            return; // nothing has been captured yet
        }
        VkImageMemoryBarrier move{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        move.oldLayout = move.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        move.srcQueueFamilyIndex        = toVulkan ? VK_QUEUE_FAMILY_EXTERNAL : m_family;
        move.dstQueueFamilyIndex        = toVulkan ? m_family : VK_QUEUE_FAMILY_EXTERNAL;
        move.srcAccessMask              = toVulkan ? 0 : VK_ACCESS_MEMORY_WRITE_BIT;
        move.dstAccessMask              = toVulkan ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT : 0;
        move.image                      = m_image;
        move.subresourceRange           = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier( commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &move );
    }

    SharedFence::~SharedFence()
    {
        if ( m_device )
        {
            vkDestroySemaphore( m_device, m_semaphore, nullptr );
        }
    }

    void SharedFence::create( ID3D11Device* device, const VulkanDevice& gpu )
    {
        m_device = gpu.m_device;
        winrt::com_ptr<ID3D11DeviceContext> context;
        device->GetImmediateContext( context.put() );
        m_context = context.as<ID3D11DeviceContext4>();
        winrt::com_ptr<ID3D11Device5> modern;
        check_hresult( device->QueryInterface( IID_PPV_ARGS( modern.put() ) ) );
        check_hresult( modern->CreateFence( 0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS( m_fence.put() ) ) );
        HANDLE handle = nullptr;
        check_hresult( m_fence->CreateSharedHandle( nullptr, GENERIC_ALL, nullptr, &handle ) );
        const winrt::handle closing{ handle };

        VkSemaphoreTypeCreateInfo type{ VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO };
        type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo info{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type };
        check( vkCreateSemaphore( m_device, &info, nullptr, &m_semaphore ), "creating a semaphore" );
        VkImportSemaphoreWin32HandleInfoKHR import{ VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR };
        import.semaphore  = m_semaphore;
        import.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT; // Direct3D 11 fences are the same kind
        import.handle     = handle;
        const PFN_vkImportSemaphoreWin32HandleKHR take =
            reinterpret_cast<PFN_vkImportSemaphoreWin32HandleKHR>( vkGetDeviceProcAddr( m_device, "vkImportSemaphoreWin32HandleKHR" ) );
        check( take( m_device, &import ), "sharing the fence" );
    }

    void SharedFence::run( Commands& commands )
    {
        const std::uint64_t ready = ++m_value;
        const std::uint64_t done  = ++m_value;
        check_hresult( m_context->Signal( m_fence.get(), ready ) );
        m_context->Flush();
        commands.submit( m_semaphore, ready, done );
        check_hresult( m_context->Wait( m_fence.get(), done ) );
    }

} // namespace crt
