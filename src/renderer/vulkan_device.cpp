#include "renderer/vulkan_device.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace crt
{

    namespace
    {

        constexpr VkImageSubresourceRange kWhole{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

        VkShaderModule shaderModule( VkDevice device, const std::vector<char>& code )
        {
            VkShaderModuleCreateInfo info{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
            info.codeSize = code.size();
            info.pCode    = reinterpret_cast<const std::uint32_t*>( code.data() );
            VkShaderModule made;
            check( vkCreateShaderModule( device, &info, nullptr, &made ), "loading a shader" );
            return made;
        }

        // The folder tools/shader_ab.py asks for a report on each shader in; null in ordinary use.
        const char* shaderReportFolder()
        {
#pragma warning( suppress : 4996 ) // getenv: read once a pipeline, on one thread
            return std::getenv( "CRTME_SHADER_REPORT" );
        }

        // What the driver made of a pipeline's fragment shader: the card's own instructions and the
        // registers they take. Only AMD's drivers tell.
        void reportShader( VkDevice device, VkPipeline pipeline, const std::string& name )
        {
            const char*                  folder = shaderReportFolder();
            const PFN_vkGetShaderInfoAMD ask    = reinterpret_cast<PFN_vkGetShaderInfoAMD>( vkGetDeviceProcAddr( device, "vkGetShaderInfoAMD" ) );
            if ( !folder || !ask )
            {
                return;
            }
            const std::string path = std::string( folder ) + "/" + name;
            std::size_t       size = 0;
            if ( ask( device, pipeline, VK_SHADER_STAGE_FRAGMENT_BIT, VK_SHADER_INFO_TYPE_DISASSEMBLY_AMD, &size, nullptr ) == VK_SUCCESS && size )
            {
                std::vector<char> text( size );
                ask( device, pipeline, VK_SHADER_STAGE_FRAGMENT_BIT, VK_SHADER_INFO_TYPE_DISASSEMBLY_AMD, &size, text.data() );
                std::ofstream( path + ".isa", std::ios::binary ).write( text.data(), std::streamsize( std::strlen( text.data() ) ) );
            }
            VkShaderStatisticsInfoAMD used{};
            size = sizeof( used );
            if ( ask( device, pipeline, VK_SHADER_STAGE_FRAGMENT_BIT, VK_SHADER_INFO_TYPE_STATISTICS_AMD, &size, &used ) == VK_SUCCESS )
            {
                std::ofstream( path + ".registers" ) << used.resourceUsage.numUsedVgprs << ' ' << used.resourceUsage.numUsedSgprs << '\n';
            }
        }

    } // namespace

    void check( VkResult result, const char* what )
    {
        if ( result != VK_SUCCESS )
        {
            throw std::runtime_error( std::string( "Vulkan failed at " ) + what + " (" + std::to_string( int( result ) ) + ")" );
        }
    }

    VulkanDevice createVulkanDevice( const std::uint8_t* adapter, std::span<const char* const> extensions )
    {
        VulkanDevice      gpu;
        VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
        app.pApplicationName = "crt-me";
        app.apiVersion       = VK_API_VERSION_1_3;
        VkInstanceCreateInfo instance{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
        instance.pApplicationInfo = &app;
        check( vkCreateInstance( &instance, nullptr, &gpu.m_instance ), "starting (is the graphics driver up to date?)" );

        std::uint32_t count = 0;
        vkEnumeratePhysicalDevices( gpu.m_instance, &count, nullptr );
        std::vector<VkPhysicalDevice> found( count );
        vkEnumeratePhysicalDevices( gpu.m_instance, &count, found.data() );
        for ( VkPhysicalDevice candidate : found )
        {
            VkPhysicalDeviceIDProperties id{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES };
            VkPhysicalDeviceProperties2  properties{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &id };
            vkGetPhysicalDeviceProperties2( candidate, &properties );
            const bool named = !adapter || ( id.deviceLUIDValid && !std::memcmp( id.deviceLUID, adapter, VK_LUID_SIZE ) );
            if ( named && properties.properties.apiVersion >= VK_API_VERSION_1_3 )
            {
                gpu.m_physical = candidate;
                break;
            }
        }
        if ( !gpu.m_physical )
        {
            throw std::runtime_error( "No graphics card with Vulkan 1.3 was found" );
        }

        vkGetPhysicalDeviceQueueFamilyProperties( gpu.m_physical, &count, nullptr );
        std::vector<VkQueueFamilyProperties> families( count );
        vkGetPhysicalDeviceQueueFamilyProperties( gpu.m_physical, &count, families.data() );
        while ( gpu.m_family < count && !( families[gpu.m_family].queueFlags & VK_QUEUE_GRAPHICS_BIT ) )
        {
            ++gpu.m_family;
        }

        std::vector<const char*> wanted{ VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME };
        wanted.insert( wanted.end(), extensions.begin(), extensions.end() );
        if ( shaderReportFolder() )
        {
            vkEnumerateDeviceExtensionProperties( gpu.m_physical, nullptr, &count, nullptr );
            std::vector<VkExtensionProperties> offered( count );
            vkEnumerateDeviceExtensionProperties( gpu.m_physical, nullptr, &count, offered.data() );
            for ( const VkExtensionProperties& extension : offered )
            {
                if ( std::strcmp( extension.extensionName, VK_AMD_SHADER_INFO_EXTENSION_NAME ) == 0 )
                {
                    wanted.push_back( VK_AMD_SHADER_INFO_EXTENSION_NAME );
                }
            }
        }
        // Out-of-range reads give zero, as the shaders were written to expect.
        VkPhysicalDeviceVulkan13Features v13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
        v13.dynamicRendering  = VK_TRUE;
        v13.robustImageAccess = VK_TRUE;
        VkPhysicalDeviceVulkan12Features v12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &v13 };
        v12.timelineSemaphore = VK_TRUE;
        // Optional: without it, the shaders that would use halves run in full precision.
        VkPhysicalDeviceVulkan12Features has12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
        VkPhysicalDeviceFeatures2        has{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &has12 };
        vkGetPhysicalDeviceFeatures2( gpu.m_physical, &has );
        gpu.m_float16     = has12.shaderFloat16 == VK_TRUE;
        v12.shaderFloat16 = has12.shaderFloat16;
        VkPhysicalDeviceVulkan11Features v11{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &v12 };
        v11.shaderDrawParameters         = VK_TRUE; // the shaders' SV_VertexID asks for it
        const float             priority = 1;
        VkDeviceQueueCreateInfo queue{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
        queue.queueFamilyIndex = gpu.m_family;
        queue.queueCount       = 1;
        queue.pQueuePriorities = &priority;
        VkDeviceCreateInfo device{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &v11 };
        device.queueCreateInfoCount    = 1;
        device.pQueueCreateInfos       = &queue;
        device.enabledExtensionCount   = std::uint32_t( wanted.size() );
        device.ppEnabledExtensionNames = wanted.data();
        check( vkCreateDevice( gpu.m_physical, &device, nullptr, &gpu.m_device ), "opening the graphics card" );
        vkGetDeviceQueue( gpu.m_device, gpu.m_family, 0, &gpu.m_queue );
        return gpu;
    }

    void destroyVulkanDevice( VulkanDevice& gpu )
    {
        if ( gpu.m_device )
        {
            vkDestroyDevice( gpu.m_device, nullptr );
        }
        if ( gpu.m_instance )
        {
            vkDestroyInstance( gpu.m_instance, nullptr );
        }
        gpu = {};
    }

    std::uint32_t memoryType( const VulkanDevice& gpu, std::uint32_t allowed, VkMemoryPropertyFlags wanted )
    {
        VkPhysicalDeviceMemoryProperties memory;
        vkGetPhysicalDeviceMemoryProperties( gpu.m_physical, &memory );
        for ( std::uint32_t type = 0; type < memory.memoryTypeCount; ++type )
        {
            if ( ( allowed & ( 1u << type ) ) && ( memory.memoryTypes[type].propertyFlags & wanted ) == wanted )
            {
                return type;
            }
        }
        throw std::runtime_error( "The graphics card has no memory of the kind needed" );
    }

    void barrier( VkCommandBuffer commands )
    {
        VkMemoryBarrier memory{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        memory.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        memory.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier( commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &memory, 0, nullptr, 0, nullptr );
    }

    void GpuImage::create( const VulkanDevice& gpu, VkCommandBuffer commands, std::uint32_t width, std::uint32_t height, VkFormat format )
    {
        reset();
        m_device = gpu.m_device;
        m_width  = width;
        m_height = height;
        m_format = format;

        VkImageCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format    = format;
        // A picture in bytes is also read as sRGB, through a second view of another format.
        const bool decodable = format == VK_FORMAT_B8G8R8A8_UNORM;
        info.flags           = decodable ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0;
        info.extent    = { width, height, 1 };
        info.mipLevels = info.arrayLayers = 1;
        info.samples                      = VK_SAMPLE_COUNT_1_BIT;
        info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        check( vkCreateImage( m_device, &info, nullptr, &m_image ), "creating an image" );

        VkMemoryRequirements wanted;
        vkGetImageMemoryRequirements( m_device, m_image, &wanted );
        VkMemoryAllocateInfo allocate{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, wanted.size,
                                       memoryType( gpu, wanted.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT ) };
        check( vkAllocateMemory( m_device, &allocate, nullptr, &m_memory ), "getting memory for an image" );
        check( vkBindImageMemory( m_device, m_image, m_memory, 0 ), "giving an image its memory" );

        VkImageViewCreateInfo view{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        view.image            = m_image;
        view.viewType         = VK_IMAGE_VIEW_TYPE_2D;
        view.format           = format;
        view.subresourceRange = kWhole;
        check( vkCreateImageView( m_device, &view, nullptr, &m_view ), "creating an image view" );
        if ( decodable )
        {
            view.format = VK_FORMAT_B8G8R8A8_SRGB;
            check( vkCreateImageView( m_device, &view, nullptr, &m_decodedView ), "creating an image view" );
        }

        VkImageMemoryBarrier move{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        move.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
        move.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
        move.srcQueueFamilyIndex = move.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        move.dstAccessMask                                  = VK_ACCESS_TRANSFER_WRITE_BIT;
        move.image                                          = m_image;
        move.subresourceRange                               = kWhole;
        vkCmdPipelineBarrier( commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &move );
        const VkClearColorValue black{};
        vkCmdClearColorImage( commands, m_image, VK_IMAGE_LAYOUT_GENERAL, &black, 1, &kWhole );
        barrier( commands );
    }

    void GpuImage::reset()
    {
        if ( m_device )
        {
            vkDestroyImageView( m_device, m_view, nullptr );
            vkDestroyImageView( m_device, m_decodedView, nullptr );
            vkDestroyImage( m_device, m_image, nullptr );
            vkFreeMemory( m_device, m_memory, nullptr );
        }
        m_device = VK_NULL_HANDLE;
        m_image  = VK_NULL_HANDLE;
        m_memory = VK_NULL_HANDLE;
        m_view   = VK_NULL_HANDLE;
        m_decodedView = VK_NULL_HANDLE;
        m_width = m_height = 0;
    }

    void GpuImage::copyFrom( VkCommandBuffer commands, VkBuffer from )
    {
        const VkBufferImageCopy all{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { m_width, m_height, 1 } };
        vkCmdCopyBufferToImage( commands, from, m_image, VK_IMAGE_LAYOUT_GENERAL, 1, &all );
        barrier( commands );
    }

    void GpuImage::copyTo( VkCommandBuffer commands, VkBuffer to ) const
    {
        barrier( commands );
        const VkBufferImageCopy all{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { m_width, m_height, 1 } };
        vkCmdCopyImageToBuffer( commands, m_image, VK_IMAGE_LAYOUT_GENERAL, to, 1, &all );
        barrier( commands );
    }

    void GpuBuffer::create( const VulkanDevice& gpu, VkDeviceSize size, VkBufferUsageFlags usage, bool deviceLocal )
    {
        reset();
        m_device = gpu.m_device;
        VkBufferCreateInfo info{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        info.size  = size;
        info.usage = usage;
        check( vkCreateBuffer( m_device, &info, nullptr, &m_buffer ), "creating a buffer" );
        VkMemoryRequirements wanted;
        vkGetBufferMemoryRequirements( m_device, m_buffer, &wanted );
        const VkMemoryPropertyFlags kind =
            deviceLocal ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        VkMemoryAllocateInfo allocate{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, wanted.size, memoryType( gpu, wanted.memoryTypeBits, kind ) };
        check( vkAllocateMemory( m_device, &allocate, nullptr, &m_memory ), "getting memory for a buffer" );
        check( vkBindBufferMemory( m_device, m_buffer, m_memory, 0 ), "giving a buffer its memory" );
        if ( !deviceLocal )
        {
            check( vkMapMemory( m_device, m_memory, 0, VK_WHOLE_SIZE, 0, &m_data ), "mapping a buffer" );
        }
    }

    void GpuBuffer::reset()
    {
        if ( m_device )
        {
            vkDestroyBuffer( m_device, m_buffer, nullptr );
            vkFreeMemory( m_device, m_memory, nullptr );
        }
        m_device = VK_NULL_HANDLE;
        m_buffer = VK_NULL_HANDLE;
        m_memory = VK_NULL_HANDLE;
        m_data   = nullptr;
    }

    Commands::~Commands()
    {
        if ( m_pool )
        {
            wait();
            vkDestroyFence( m_gpu.m_device, m_fence, nullptr );
            vkDestroyCommandPool( m_gpu.m_device, m_pool, nullptr );
        }
    }

    void Commands::create( const VulkanDevice& gpu )
    {
        m_gpu = gpu;
        VkCommandPoolCreateInfo pool{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, gpu.m_family };
        check( vkCreateCommandPool( gpu.m_device, &pool, nullptr, &m_pool ), "creating a command pool" );
        VkCommandBufferAllocateInfo allocate{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, m_pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 };
        check( vkAllocateCommandBuffers( gpu.m_device, &allocate, &m_commands ), "creating a command buffer" );
        VkFenceCreateInfo fence{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        check( vkCreateFence( gpu.m_device, &fence, nullptr, &m_fence ), "creating a fence" );
    }

    VkCommandBuffer Commands::begin()
    {
        wait();
        VkCommandBufferBeginInfo info{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
        info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check( vkBeginCommandBuffer( m_commands, &info ), "starting to record" );
        return m_commands;
    }

    void Commands::submit( VkSemaphore timeline, std::uint64_t after, std::uint64_t done )
    {
        check( vkEndCommandBuffer( m_commands ), "recording" );
        VkTimelineSemaphoreSubmitInfo values{ VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO };
        values.waitSemaphoreValueCount = values.signalSemaphoreValueCount = 1;
        values.pWaitSemaphoreValues                                       = &after;
        values.pSignalSemaphoreValues                                     = &done;
        const VkPipelineStageFlags stage                                  = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkSubmitInfo               info{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
        info.commandBufferCount = 1;
        info.pCommandBuffers    = &m_commands;
        if ( timeline )
        {
            info.pNext              = &values;
            info.waitSemaphoreCount = info.signalSemaphoreCount = 1;
            info.pWaitSemaphores = info.pSignalSemaphores = &timeline;
            info.pWaitDstStageMask                        = &stage;
        }
        check( vkResetFences( m_gpu.m_device, 1, &m_fence ), "resetting a fence" );
        check( vkQueueSubmit( m_gpu.m_queue, 1, &info, m_fence ), "submitting work" );
        m_queued = true;
    }

    void Commands::wait()
    {
        if ( m_queued )
        {
            check( vkWaitForFences( m_gpu.m_device, 1, &m_fence, VK_TRUE, UINT64_MAX ), "waiting for the graphics card" );
            m_queued = false;
        }
    }

    GpuTimer::~GpuTimer()
    {
        if ( m_device )
        {
            vkDestroyQueryPool( m_device, m_pool, nullptr );
        }
    }

    void GpuTimer::create( const VulkanDevice& gpu, std::uint32_t marks )
    {
        m_device   = gpu.m_device;
        m_capacity = marks + 1; // and the start
        VkQueryPoolCreateInfo info{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, m_capacity };
        check( vkCreateQueryPool( m_device, &info, nullptr, &m_pool ), "creating a timer" );
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties( gpu.m_physical, &properties );
        m_tick = properties.limits.timestampPeriod * 1e-6;
    }

    void GpuTimer::start( VkCommandBuffer commands )
    {
        m_rows.clear();
        vkCmdResetQueryPool( commands, m_pool, 0, m_capacity );
        vkCmdWriteTimestamp( commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, m_pool, 0 );
    }

    void GpuTimer::mark( VkCommandBuffer commands, std::uint32_t row )
    {
        if ( m_rows.size() + 1 < m_capacity )
        {
            m_rows.push_back( row );
            vkCmdWriteTimestamp( commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, m_pool, std::uint32_t( m_rows.size() ) );
        }
    }

    bool GpuTimer::read( std::span<double> total )
    {
        if ( m_rows.empty() )
        {
            return false;
        }
        std::vector<std::uint64_t> ticks( m_rows.size() + 1 );
        check( vkGetQueryPoolResults( m_device, m_pool, 0, std::uint32_t( ticks.size() ), ticks.size() * sizeof( ticks[0] ), ticks.data(), sizeof( ticks[0] ),
                                      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT ),
               "reading the timer" );
        for ( std::size_t i = 0; i < m_rows.size(); ++i )
        {
            total[m_rows[i]] += double( ticks[i + 1] - ticks[i] ) * m_tick;
        }
        m_rows.clear();
        return true;
    }

    PassSet::~PassSet()
    {
        if ( !m_gpu.m_device )
        {
            return;
        }
        for ( VkPipeline pipeline : m_pipelines )
        {
            vkDestroyPipeline( m_gpu.m_device, pipeline, nullptr );
        }
        vkDestroySampler( m_gpu.m_device, m_sampler, nullptr );
        vkDestroyPipelineLayout( m_gpu.m_device, m_layout, nullptr );
        vkDestroyDescriptorSetLayout( m_gpu.m_device, m_setLayout, nullptr );
    }

    void PassSet::create( const VulkanDevice& gpu, VkCommandBuffer commands, std::size_t constantBytes )
    {
        m_gpu           = gpu;
        m_constantBytes = constantBytes;
        m_push          = reinterpret_cast<PFN_vkCmdPushDescriptorSetKHR>( vkGetDeviceProcAddr( gpu.m_device, "vkCmdPushDescriptorSetKHR" ) );

        VkSamplerCreateInfo sampler{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.maxLod                                                     = VK_LOD_CLAMP_NONE;
        check( vkCreateSampler( gpu.m_device, &sampler, nullptr, &m_sampler ), "creating the sampler" );

        // The numbers are those the shaders are compiled with: constants at 0, textures from 1, the
        // sampler at 16.
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        bindings.push_back( { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_ALL_GRAPHICS, nullptr } );
        for ( std::uint32_t slot = 0; slot < kSlots; ++slot )
        {
            bindings.push_back( { 1 + slot, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr } );
        }
        bindings.push_back( { 16, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr } );
        VkDescriptorSetLayoutCreateInfo set{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        set.flags        = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
        set.bindingCount = std::uint32_t( bindings.size() );
        set.pBindings    = bindings.data();
        check( vkCreateDescriptorSetLayout( gpu.m_device, &set, nullptr, &m_setLayout ), "creating the set layout" );
        VkPipelineLayoutCreateInfo layout{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        layout.setLayoutCount = 1;
        layout.pSetLayouts    = &m_setLayout;
        check( vkCreatePipelineLayout( gpu.m_device, &layout, nullptr, &m_layout ), "creating the pipeline layout" );

        m_constants.create( gpu, constantBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true );
        m_blank.create( gpu, commands, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT );
    }

    VkPipeline PassSet::pipeline( const ShaderLoader& shader, const char* vertex, const char* fragment, VkFormat format, bool blend )
    {
        VkPipelineShaderStageCreateInfo stages[2]{ { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO },
                                                   { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
        stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = shaderModule( m_gpu.m_device, shader( vertex ) );
        stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = shaderModule( m_gpu.m_device, shader( fragment ) );
        stages[0].pName = stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo   input{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        VkPipelineInputAssemblyStateCreateInfo assembly{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewports{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        viewports.viewportCount = viewports.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        raster.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo samples{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState write{};
        write.colorWriteMask      = 0xf;
        write.blendEnable         = blend;
        write.srcColorBlendFactor = write.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        write.dstColorBlendFactor = write.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        VkPipelineColorBlendStateCreateInfo blending{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        blending.attachmentCount = 1;
        blending.pAttachments    = &write;
        const VkDynamicState             changing[]{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dynamic{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dynamic.dynamicStateCount = 2;
        dynamic.pDynamicStates    = changing;
        VkPipelineRenderingCreateInfo rendering{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        rendering.colorAttachmentCount    = 1;
        rendering.pColorAttachmentFormats = &format;

        VkGraphicsPipelineCreateInfo info{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering };
        info.stageCount          = 2;
        info.pStages             = stages;
        info.pVertexInputState   = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState      = &viewports;
        info.pRasterizationState = &raster;
        info.pMultisampleState   = &samples;
        info.pColorBlendState    = &blending;
        info.pDynamicState       = &dynamic;
        info.layout              = m_layout;
        VkPipeline made;
        check( vkCreateGraphicsPipelines( m_gpu.m_device, VK_NULL_HANDLE, 1, &info, nullptr, &made ), "creating a pipeline" );
        m_pipelines.push_back( made );
        // Some are built twice, for two target formats, so the format is part of the name.
        reportShader( m_gpu.m_device, made, std::string( fragment ) + "-" + std::to_string( int( format ) ) );
        vkDestroyShaderModule( m_gpu.m_device, stages[0].module, nullptr );
        vkDestroyShaderModule( m_gpu.m_device, stages[1].module, nullptr );
        return made;
    }

    void PassSet::constants( VkCommandBuffer commands, const void* data )
    {
        barrier( commands ); // the pass before may still be reading the last ones
        vkCmdUpdateBuffer( commands, m_constants.buffer(), 0, m_constantBytes, data );
        barrier( commands );
    }

    void PassSet::draw( VkCommandBuffer commands, VkPipeline pipeline, VkImageView target, std::uint32_t width, std::uint32_t height )
    {
        VkRenderingAttachmentInfo colour{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colour.imageView   = target;
        colour.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        colour.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
        colour.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;

        VkRenderingInfo rendering{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendering.renderArea = { { 0, 0 }, { width, height } };
        rendering.layerCount = rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments                           = &colour;

        const VkDescriptorBufferInfo                 block{ m_constants.buffer(), 0, VK_WHOLE_SIZE };
        std::array<VkDescriptorImageInfo, kSlots>    images{};
        const VkDescriptorImageInfo                  sampler{ m_sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED };
        std::array<VkWriteDescriptorSet, kSlots + 2> writes{};
        writes[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &block };
        for ( std::uint32_t slot = 0; slot < kSlots; ++slot )
        {
            images[slot]     = { VK_NULL_HANDLE, m_bound[slot] ? m_bound[slot] : m_blank.view(), VK_IMAGE_LAYOUT_GENERAL };
            writes[1 + slot] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,      VK_NULL_HANDLE, 1 + slot, 0, 1,
                                 VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,       &images[slot] };
        }
        writes[kSlots + 1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 16, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, &sampler };

        barrier( commands );
        vkCmdBeginRendering( commands, &rendering );
        vkCmdBindPipeline( commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline );
        m_push( commands, VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 0, std::uint32_t( writes.size() ), writes.data() );
        const VkViewport viewport{ 0, 0, float( width ), float( height ), 0, 1 };
        vkCmdSetViewport( commands, 0, 1, &viewport );
        vkCmdSetScissor( commands, 0, 1, &rendering.renderArea );
        vkCmdDraw( commands, 3, 1, 0, 0 );
        vkCmdEndRendering( commands );
    }

} // namespace crt
