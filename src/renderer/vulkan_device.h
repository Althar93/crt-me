#ifndef CRTME_RENDERER_VULKAN_DEVICE_H
#define CRTME_RENDERER_VULKAN_DEVICE_H

//! The little of Vulkan the renderer is built from: the device, images, memory, command
//! buffers, and passes that each draw one full-screen triangle. No OS code.
#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace crt
{

    //! The device to work on. Whoever makes it (createVulkanDevice, or a host of the library) owns it.
    struct VulkanDevice
    {
        VkInstance       m_instance = VK_NULL_HANDLE;
        VkPhysicalDevice m_physical = VK_NULL_HANDLE;
        VkDevice         m_device   = VK_NULL_HANDLE;
        VkQueue          m_queue    = VK_NULL_HANDLE;
        std::uint32_t    m_family   = 0;
        bool             m_float16  = false; //!< 16-bit arithmetic in shaders (shaderFloat16) is enabled
    };

    //! Makes a device of the renderer's own, for programs that have none to lend it.
    //! adapter: eight bytes naming the card to use (a Windows LUID), or null for the first that will do.
    //! extensions: what the caller needs of the device beyond the renderer's own.
    VulkanDevice createVulkanDevice( const std::uint8_t* adapter, std::span<const char* const> extensions );
    void         destroyVulkanDevice( VulkanDevice& gpu );

    //! Gives the SPIR-V of a shader, by the name of its entry point.
    using ShaderLoader = std::function<std::vector<char>( const char* entry )>;

    //! Throws std::runtime_error saying what failed.
    void check( VkResult result, const char* what );

    std::uint32_t memoryType( const VulkanDevice& gpu, std::uint32_t allowed, VkMemoryPropertyFlags wanted );

    //! Makes everything written so far visible to what comes after.
    void barrier( VkCommandBuffer commands );

    //! An image with its memory and view. It is used in the general layout throughout, which keeps the
    //! passes free of layout bookkeeping.
    class GpuImage
    {
      public:
        GpuImage()                             = default;
        GpuImage( const GpuImage& )            = delete;
        GpuImage& operator=( const GpuImage& ) = delete;
        ~GpuImage()
        {
            reset();
        }

        //! commands receives the move into the general layout and a clear to transparent black.
        void create( const VulkanDevice& gpu, VkCommandBuffer commands, std::uint32_t width, std::uint32_t height, VkFormat format );
        void reset();

        //! Records a copy of tightly packed pixels into the image. from must outlive the commands.
        void copyFrom( VkCommandBuffer commands, VkBuffer from );
        void copyTo( VkCommandBuffer commands, VkBuffer to ) const;

        VkImage image() const
        {
            return m_image;
        }
        VkImageView view() const
        {
            return m_view;
        }
        VkFormat format() const
        {
            return m_format;
        }
        //! For a B8G8R8A8_UNORM image, the same read as sRGB: the sampler gives linear light. Else null.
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
        VkDevice       m_device = VK_NULL_HANDLE;
        VkImage        m_image  = VK_NULL_HANDLE;
        VkDeviceMemory m_memory = VK_NULL_HANDLE;
        VkImageView    m_view   = VK_NULL_HANDLE;
        VkImageView    m_decodedView = VK_NULL_HANDLE;
        VkFormat       m_format = VK_FORMAT_UNDEFINED;
        std::uint32_t  m_width  = 0;
        std::uint32_t  m_height = 0;
    };

    //! A buffer the CPU can see, for carrying pixels to and from images.
    class GpuBuffer
    {
      public:
        GpuBuffer()                              = default;
        GpuBuffer( const GpuBuffer& )            = delete;
        GpuBuffer& operator=( const GpuBuffer& ) = delete;
        ~GpuBuffer()
        {
            reset();
        }

        void create( const VulkanDevice& gpu, VkDeviceSize size, VkBufferUsageFlags usage, bool deviceLocal = false );
        void reset();

        VkBuffer buffer() const
        {
            return m_buffer;
        }
        void* data() const
        {
            return m_data;
        } // null for a device-local buffer

      private:
        VkDevice       m_device = VK_NULL_HANDLE;
        VkBuffer       m_buffer = VK_NULL_HANDLE;
        VkDeviceMemory m_memory = VK_NULL_HANDLE;
        void*          m_data   = nullptr;
    };

    //! One command buffer and the fence that says it has run. One lot of work at a time.
    class Commands
    {
      public:
        Commands()                             = default;
        Commands( const Commands& )            = delete;
        Commands& operator=( const Commands& ) = delete;
        ~Commands();

        void create( const VulkanDevice& gpu );
        //! Waits for the last lot to have run, then starts recording.
        VkCommandBuffer begin();
        //! Ends recording and queues it, between two points of a timeline semaphore if one is given.
        void submit( VkSemaphore timeline = VK_NULL_HANDLE, std::uint64_t after = 0, std::uint64_t done = 0 );
        void wait();

      private:
        VulkanDevice    m_gpu;
        VkCommandPool   m_pool     = VK_NULL_HANDLE;
        VkCommandBuffer m_commands = VK_NULL_HANDLE;
        VkFence         m_fence    = VK_NULL_HANDLE;
        bool            m_queued   = false;
    };

    //! Times the stretches of a command buffer on the GPU: each mark closes the stretch since the one
    //! before and counts it to a numbered row.
    class GpuTimer
    {
      public:
        GpuTimer()                             = default;
        GpuTimer( const GpuTimer& )            = delete;
        GpuTimer& operator=( const GpuTimer& ) = delete;
        ~GpuTimer();

        //! marks: the most there will be in one command buffer.
        void create( const VulkanDevice& gpu, std::uint32_t marks );
        void start( VkCommandBuffer commands );
        void mark( VkCommandBuffer commands, std::uint32_t row );
        //! Adds each row's milliseconds to total. The commands must have run. False if nothing was
        //! timed since the last read.
        bool read( std::span<double> total );

      private:
        VkDevice                   m_device = VK_NULL_HANDLE;
        VkQueryPool                m_pool   = VK_NULL_HANDLE;
        std::vector<std::uint32_t> m_rows; //!< of the marks made
        std::uint32_t              m_capacity = 0;
        double                     m_tick     = 0; //!< milliseconds
    };

    //! A set of shaders that are handed their values the same way: one block of constants, a few
    //! textures in numbered slots and one sampler, all clamped and linear.
    class PassSet
    {
      public:
        static constexpr std::uint32_t kSlots = 10;

        PassSet()                            = default;
        PassSet( const PassSet& )            = delete;
        PassSet& operator=( const PassSet& ) = delete;
        ~PassSet();

        //! commands receives the setting up of the blank image that stands in for empty slots.
        void create( const VulkanDevice& gpu, VkCommandBuffer commands, std::size_t constantBytes );

        //! blend: lays the result, premultiplied, over what is there.
        VkPipeline pipeline( const ShaderLoader& shader, const char* vertex, const char* fragment, VkFormat format, bool blend = false );

        void constants( VkCommandBuffer commands, const void* data );
        //! What a slot holds until it is bound again; a null view reads as zero.
        void bind( std::uint32_t slot, VkImageView view )
        {
            m_bound[slot] = view;
        }
        void draw( VkCommandBuffer commands, VkPipeline pipeline, VkImageView target, std::uint32_t width, std::uint32_t height );

      private:
        VulkanDevice                    m_gpu;
        VkDescriptorSetLayout           m_setLayout = VK_NULL_HANDLE;
        VkPipelineLayout                m_layout    = VK_NULL_HANDLE;
        VkSampler                       m_sampler   = VK_NULL_HANDLE;
        std::vector<VkPipeline>         m_pipelines;
        GpuBuffer                       m_constants;
        std::size_t                     m_constantBytes = 0;
        GpuImage                        m_blank;
        std::array<VkImageView, kSlots> m_bound{};
        PFN_vkCmdPushDescriptorSetKHR   m_push = nullptr;
    };

} // namespace crt

#endif // CRTME_RENDERER_VULKAN_DEVICE_H
