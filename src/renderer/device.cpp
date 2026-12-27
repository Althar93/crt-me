#include "renderer/device.h"

#include <cstring>
#include <stdexcept>
#include <vector>

namespace crt
{

    Gpu createGpu( const std::uint8_t* adapter, std::span<const char* const> extensions )
    {
        Gpu               gpu;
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
        // Out-of-range reads give zero, as the shaders were written to expect.
        VkPhysicalDeviceVulkan13Features v13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
        v13.dynamicRendering  = VK_TRUE;
        v13.robustImageAccess = VK_TRUE;
        VkPhysicalDeviceVulkan12Features v12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &v13 };
        v12.timelineSemaphore = VK_TRUE;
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

    void destroyGpu( Gpu& gpu )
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

} // namespace crt
