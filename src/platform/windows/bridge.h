#ifndef CRTME_PLATFORM_WINDOWS_BRIDGE_H
#define CRTME_PLATFORM_WINDOWS_BRIDGE_H

//! Where Direct3D 11, which Windows hands us captured frames and takes finished ones through, meets
//! the Vulkan renderer: textures both can see, and a fence that says whose turn it is.
#include <d3d11_4.h>
#include <winrt/base.h>

#include <cstdint>

#include "renderer/vulkan_device.h"

namespace crt
{

    //! A BGRA texture made in Direct3D and seen by Vulkan as the same memory.
    class SharedTexture
    {
      public:
        SharedTexture()                                  = default;
        SharedTexture( const SharedTexture& )            = delete;
        SharedTexture& operator=( const SharedTexture& ) = delete;
        ~SharedTexture()
        {
            reset();
        }

        //! format: B8G8R8A8_UNORM, or _SRGB for one that is rendered to in linear light.
        void create( ID3D11Device* device, const VulkanDevice& gpu, std::uint32_t width, std::uint32_t height, VkFormat format );
        void reset();
        //! Takes the image over from Direct3D before using it, and hands it back afterwards.
        void acquire( VkCommandBuffer commands ) const
        {
            transfer( commands, true );
        }
        void release( VkCommandBuffer commands ) const
        {
            transfer( commands, false );
        }

        ID3D11Texture2D* texture() const
        {
            return m_texture.get();
        }
        VkImageView view() const
        {
            return m_view;
        }
        //! For a B8G8R8A8_UNORM texture, the same read as sRGB: the sampler gives linear light. Else null.
        VkImageView decodedView() const
        {
            return m_decodedView;
        }
        std::uint32_t width() const
        {
            return m_width;
        }
        std::uint32_t height() const
        {
            return m_height;
        }

      private:
        void transfer( VkCommandBuffer commands, bool toVulkan ) const;

        winrt::com_ptr<ID3D11Texture2D> m_texture;
        VkDevice                        m_device = VK_NULL_HANDLE;
        std::uint32_t                   m_family = 0;
        VkImage                         m_image  = VK_NULL_HANDLE;
        VkDeviceMemory                  m_memory = VK_NULL_HANDLE;
        VkImageView                     m_view   = VK_NULL_HANDLE;
        VkImageView                     m_decodedView = VK_NULL_HANDLE;
        std::uint32_t                   m_width  = 0;
        std::uint32_t                   m_height = 0;
    };

    //! One fence, a timeline to both sides.
    class SharedFence
    {
      public:
        SharedFence()                                = default;
        SharedFence( const SharedFence& )            = delete;
        SharedFence& operator=( const SharedFence& ) = delete;
        ~SharedFence();

        void create( ID3D11Device* device, const VulkanDevice& gpu );

        //! Queues the Vulkan commands after everything Direct3D has been given so far, and makes what
        //! Direct3D is given next wait for them.
        void run( Commands& commands );

      private:
        winrt::com_ptr<ID3D11DeviceContext4> m_context;
        winrt::com_ptr<ID3D11Fence>          m_fence;
        VkDevice                             m_device    = VK_NULL_HANDLE;
        VkSemaphore                          m_semaphore = VK_NULL_HANDLE;
        std::uint64_t                        m_value     = 0; //!< the last point of the fence handed out
    };

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_BRIDGE_H
