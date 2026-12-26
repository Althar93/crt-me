// Throwaway prototype: can a Vulkan renderer sit between D3D11 textures (what Windows capture
// hands over) and the see-through overlay (which only D3D11 and DirectComposition can present)?
//
//   D3D11 source -> shared texture -> Vulkan pass -> shared texture -> D3D11 swap chain
//
// Run with --validate to have the Vulkan validation layer watch.
#include <windows.h>
#include <d3d11_4.h>
#include <dcomp.h>
#include <dxgi1_4.h>
#include <vulkan/vulkan.h>
#include <winrt/base.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using winrt::check_hresult;
using winrt::com_ptr;

namespace
{

int validationErrors = 0;

void check(VkResult result, const char* what)
{
    if (result != VK_SUCCESS)
    {
        std::printf("FAILED: %s (VkResult %d)\n", what, int(result));
        std::exit(1);
    }
}

std::vector<char> readFile(const std::string& name)
{
    std::ifstream file(SHADER_DIR + name, std::ios::binary);
    if (!file)
    {
        std::printf("FAILED: missing %s\n", name.c_str());
        std::exit(1);
    }
    return {std::istreambuf_iterator<char>(file), {}};
}

struct D3D
{
    com_ptr<ID3D11Device5> device;
    com_ptr<ID3D11DeviceContext4> context;
    com_ptr<IDXGIAdapter> adapter;
    com_ptr<ID3D11VertexShader> vertex;
    com_ptr<ID3D11PixelShader> pixel;
    com_ptr<ID3D11Fence> fence;
    HANDLE reached = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::uint64_t value = 0; // the last point of the fence handed out

    void create()
    {
        com_ptr<ID3D11Device> base;
        com_ptr<ID3D11DeviceContext> baseContext;
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                        base.put(), nullptr, baseContext.put()));
        device = base.as<ID3D11Device5>();
        context = baseContext.as<ID3D11DeviceContext4>();
        check_hresult(base.as<IDXGIDevice>()->GetAdapter(adapter.put()));
        auto vs = readFile("vsMain.cso"), ps = readFile("psMain.cso");
        check_hresult(device->CreateVertexShader(vs.data(), vs.size(), nullptr, vertex.put()));
        check_hresult(device->CreatePixelShader(ps.data(), ps.size(), nullptr, pixel.put()));
        check_hresult(device->CreateFence(0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(fence.put())));
    }

    com_ptr<ID3D11Texture2D> texture(UINT width, UINT height, bool shared, const void* pixels = nullptr)
    {
        D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT,
                                  D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0,
                                  shared ? UINT(D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE) : 0u};
        D3D11_SUBRESOURCE_DATA data{pixels, width * 4, 0};
        com_ptr<ID3D11Texture2D> made;
        check_hresult(device->CreateTexture2D(&desc, pixels ? &data : nullptr, made.put()));
        return made;
    }

    void wait(std::uint64_t point)
    {
        check_hresult(fence->SetEventOnCompletion(point, reached));
        WaitForSingleObject(reached, INFINITE);
    }

    std::vector<std::uint8_t> read(ID3D11Texture2D* from)
    {
        D3D11_TEXTURE2D_DESC desc;
        from->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = desc.MiscFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        com_ptr<ID3D11Texture2D> staging;
        check_hresult(device->CreateTexture2D(&desc, nullptr, staging.put()));
        context->CopyResource(staging.get(), from);
        D3D11_MAPPED_SUBRESOURCE mapped;
        check_hresult(context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
        std::vector<std::uint8_t> pixels(size_t(desc.Width) * desc.Height * 4);
        for (UINT y = 0; y < desc.Height; ++y)
        {
            std::memcpy(&pixels[size_t(y) * desc.Width * 4], static_cast<const std::uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch,
                        size_t(desc.Width) * 4);
        }
        context->Unmap(staging.get(), 0);
        return pixels;
    }
};

VKAPI_ATTR VkBool32 VKAPI_CALL heard(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
                                     const VkDebugUtilsMessengerCallbackDataEXT* data, void*)
{
    // General messages are the loader's, about other software's layers.
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT && (type & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT))
    {
        ++validationErrors;
        std::printf("validation: %s\n", data->pMessage);
    }
    return VK_FALSE;
}

struct Vulkan
{
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    std::uint32_t family = 0;
    VkCommandPool pool{};
    VkDescriptorSetLayout setLayout{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkSemaphore fence{}; // the D3D11 fence, seen from this side

    void create(const LUID& adapter, bool validate)
    {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_3;
        std::vector<const char*> extensions{VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        const char* layer = "VK_LAYER_KHRONOS_validation";
        VkDebugUtilsMessengerCreateInfoEXT messenger{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
        messenger.pfnUserCallback = heard;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        if (validate)
        {
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
            info.enabledLayerCount = 1;
            info.ppEnabledLayerNames = &layer;
            info.pNext = &messenger;
        }
        info.enabledExtensionCount = std::uint32_t(extensions.size());
        info.ppEnabledExtensionNames = extensions.data();
        check(vkCreateInstance(&info, nullptr, &instance), "instance");
        if (validate)
        {
            auto make = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
            VkDebugUtilsMessengerEXT kept;
            check(make(instance, &messenger, nullptr, &kept), "messenger");
        }

        // Textures can only be shared on one graphics card, so take the one D3D11 is using.
        std::uint32_t count = 0;
        vkEnumeratePhysicalDevices(instance, &count, nullptr);
        std::vector<VkPhysicalDevice> found(count);
        vkEnumeratePhysicalDevices(instance, &count, found.data());
        for (VkPhysicalDevice candidate : found)
        {
            VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
            VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &id};
            vkGetPhysicalDeviceProperties2(candidate, &properties);
            if (id.deviceLUIDValid && !std::memcmp(id.deviceLUID, &adapter, sizeof(adapter)))
            {
                physical = candidate;
                std::printf("device: %s\n", properties.properties.deviceName);
            }
        }
        check(physical ? VK_SUCCESS : VK_ERROR_INITIALIZATION_FAILED, "matching D3D11's graphics card");

        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
        while (!(families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT))
        {
            ++family;
        }
        const float priority = 1;
        VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, family, 1, &priority};
        const char* needed[]{VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME};
        VkPhysicalDeviceVulkan13Features modern{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        modern.dynamicRendering = VK_TRUE;
        VkPhysicalDeviceVulkan12Features timeline{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &modern};
        timeline.timelineSemaphore = VK_TRUE;
        // Slang's SPIR-V for SV_VertexID asks for this.
        VkPhysicalDeviceVulkan11Features vertex{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &timeline};
        vertex.shaderDrawParameters = VK_TRUE;
        VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &vertex};
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        deviceInfo.enabledExtensionCount = std::uint32_t(std::size(needed));
        deviceInfo.ppEnabledExtensionNames = needed;
        check(vkCreateDevice(physical, &deviceInfo, nullptr, &device), "device");
        vkGetDeviceQueue(device, family, 0, &queue);

        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, family};
        check(vkCreateCommandPool(device, &poolInfo, nullptr, &pool), "command pool");
        createPipeline();
    }

    VkShaderModule module(const std::string& name)
    {
        const std::vector<char> code = readFile(name);
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = code.size();
        info.pCode = reinterpret_cast<const std::uint32_t*>(code.data());
        VkShaderModule made;
        check(vkCreateShaderModule(device, &info, nullptr, &made), "shader module");
        return made;
    }

    void createPipeline()
    {
        VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 1, &binding};
        check(vkCreateDescriptorSetLayout(device, &setInfo, nullptr, &setLayout), "set layout");
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &setLayout};
        check(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout), "pipeline layout");

        VkPipelineShaderStageCreateInfo stages[2]{{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = module("vsMain.spv");
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = module("psMain.spv");
        stages[0].pName = stages[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewports{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewports.viewportCount = viewports.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState write{};
        write.colorWriteMask = 0xf;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = 1;
        blend.pAttachments = &write;
        const VkDynamicState changing[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, changing};
        const VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachmentFormats = &format;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering};
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewports;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pColorBlendState = &blend;
        info.pDynamicState = &dynamic;
        info.layout = layout;
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline), "pipeline");
    }

    void importFence(ID3D11Fence* from)
    {
        HANDLE handle = nullptr;
        check_hresult(from->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &handle));
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
        type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
        check(vkCreateSemaphore(device, &info, nullptr, &fence), "semaphore");
        VkImportSemaphoreWin32HandleInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
        import.semaphore = fence;
        import.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT; // D3D11 fences are the same kind
        import.handle = handle;
        auto take = reinterpret_cast<PFN_vkImportSemaphoreWin32HandleKHR>(vkGetDeviceProcAddr(device, "vkImportSemaphoreWin32HandleKHR"));
        check(take(device, &import), "importing the fence");
        CloseHandle(handle);
    }

    struct Image
    {
        VkImage image{};
        VkDeviceMemory memory{};
        VkImageView view{};
    };

    // The same memory as a shared D3D11 texture.
    Image importTexture(ID3D11Texture2D* from, std::uint32_t width, std::uint32_t height)
    {
        HANDLE handle = nullptr;
        com_ptr<IDXGIResource1> resource;
        check_hresult(from->QueryInterface(IID_PPV_ARGS(resource.put())));
        check_hresult(resource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handle));

        constexpr auto kind = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
        Image made;
        VkExternalMemoryImageCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, nullptr, kind};
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &external};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = VK_FORMAT_B8G8R8A8_UNORM;
        info.extent = {width, height, 1};
        info.mipLevels = info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        check(vkCreateImage(device, &info, nullptr, &made.image), "image");

        auto properties = reinterpret_cast<PFN_vkGetMemoryWin32HandlePropertiesKHR>(vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandlePropertiesKHR"));
        VkMemoryWin32HandlePropertiesKHR allowed{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
        check(properties(device, kind, handle, &allowed), "handle properties");
        VkMemoryRequirements wanted;
        vkGetImageMemoryRequirements(device, made.image, &wanted);
        const std::uint32_t types = wanted.memoryTypeBits & allowed.memoryTypeBits;
        check(types ? VK_SUCCESS : VK_ERROR_FEATURE_NOT_PRESENT, "finding memory for the shared texture");
        std::uint32_t type = 0;
        while (!(types & (1u << type)))
        {
            ++type;
        }
        VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, made.image};
        VkImportMemoryWin32HandleInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR, &dedicated, kind, handle};
        VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &import, wanted.size, type};
        check(vkAllocateMemory(device, &allocate, nullptr, &made.memory), "importing the texture");
        check(vkBindImageMemory(device, made.image, made.memory, 0), "binding the texture");
        CloseHandle(handle);

        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = made.image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = info.format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        check(vkCreateImageView(device, &view, nullptr, &made.view), "image view");
        return made;
    }

    // Takes a shared image over from D3D11, or hands it back.
    void transfer(VkCommandBuffer commands, VkImage image, bool toVulkan, VkImageLayout inside)
    {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.oldLayout = toVulkan ? VK_IMAGE_LAYOUT_GENERAL : inside;
        barrier.newLayout = toVulkan ? inside : VK_IMAGE_LAYOUT_GENERAL;
        barrier.srcQueueFamilyIndex = toVulkan ? VK_QUEUE_FAMILY_EXTERNAL : family;
        barrier.dstQueueFamilyIndex = toVulkan ? family : VK_QUEUE_FAMILY_EXTERNAL;
        barrier.srcAccessMask = toVulkan ? 0 : VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask = toVulkan ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT : 0;
        barrier.image = image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    // The commands for one frame at one size, recorded once.
    VkCommandBuffer record(const Image& input, const Image& output, std::uint32_t width, std::uint32_t height)
    {
        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1};
        VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 1, 1, &size};
        VkDescriptorPool descriptors;
        check(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptors), "descriptor pool");
        VkDescriptorSetAllocateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, descriptors, 1, &setLayout};
        VkDescriptorSet set;
        check(vkAllocateDescriptorSets(device, &setInfo, &set), "descriptor set");
        VkDescriptorImageInfo source{VK_NULL_HANDLE, input.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &source};
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);

        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        VkCommandBuffer commands;
        check(vkAllocateCommandBuffers(device, &allocate, &commands), "command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT; // a frame may still be queued
        check(vkBeginCommandBuffer(commands, &begin), "begin");
        transfer(commands, input.image, true, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transfer(commands, output.image, true, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo target{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        target.imageView = output.view;
        target.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        target.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        target.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea = {{0, 0}, {width, height}};
        rendering.layerCount = rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &target;
        vkCmdBeginRendering(commands, &rendering);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
        VkViewport viewport{0, 0, float(width), float(height), 0, 1};
        vkCmdSetViewport(commands, 0, 1, &viewport);
        vkCmdSetScissor(commands, 0, 1, &rendering.renderArea);
        vkCmdDraw(commands, 3, 1, 0, 0);
        vkCmdEndRendering(commands);
        transfer(commands, input.image, false, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transfer(commands, output.image, false, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        check(vkEndCommandBuffer(commands), "end");
        return commands;
    }

    // Waits on the GPU for the fence to reach `after`, runs, then sets it to `done`.
    void submit(VkCommandBuffer commands, std::uint64_t after, std::uint64_t done)
    {
        VkTimelineSemaphoreSubmitInfo values{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        values.waitSemaphoreValueCount = values.signalSemaphoreValueCount = 1;
        values.pWaitSemaphoreValues = &after;
        values.pSignalSemaphoreValues = &done;
        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO, &values, 1, &fence, &stage, 1, &commands, 1, &fence};
        check(vkQueueSubmit(queue, 1, &info, VK_NULL_HANDLE), "submit");
    }

    // What a Vulkan swap chain on this window could do about transparency.
    void reportCompositeAlpha(HWND window, const char* what)
    {
        VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, nullptr, 0, GetModuleHandleW(nullptr), window};
        VkSurfaceKHR surface;
        check(vkCreateWin32SurfaceKHR(instance, &info, nullptr, &surface), "surface");
        VkSurfaceCapabilitiesKHR able;
        check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &able), "surface capabilities");
        const VkCompositeAlphaFlagsKHR a = able.supportedCompositeAlpha;
        std::printf("vulkan surface on %s: opaque=%d premultiplied=%d postmultiplied=%d inherit=%d\n", what, !!(a & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR),
                    !!(a & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR), !!(a & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR),
                    !!(a & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR));
        vkDestroySurfaceKHR(instance, surface, nullptr);
    }
};

// Everything one size needs, on both sides.
struct Bridge
{
    UINT width, height;
    com_ptr<ID3D11Texture2D> source, in, out, ownOut, last;
    com_ptr<ID3D11ShaderResourceView> inView;
    com_ptr<ID3D11RenderTargetView> ownTarget;
    VkCommandBuffer commands{};

    Bridge(D3D& d3d, Vulkan& vulkan, UINT w, UINT h) : width(w), height(h)
    {
        std::vector<std::uint8_t> pattern(size_t(w) * h * 4);
        for (UINT y = 0; y < h; ++y)
        {
            for (UINT x = 0; x < w; ++x)
            {
                std::uint8_t* p = &pattern[(size_t(y) * w + x) * 4];
                p[0] = std::uint8_t(x), p[1] = std::uint8_t(y), p[2] = std::uint8_t(x ^ y), p[3] = 255;
            }
        }
        source = d3d.texture(w, h, false, pattern.data()); // stands in for a captured frame
        in = d3d.texture(w, h, true);
        out = d3d.texture(w, h, true);
        ownOut = d3d.texture(w, h, false);
        last = d3d.texture(w, h, false); // stands in for the back buffer
        check_hresult(d3d.device->CreateShaderResourceView(in.get(), nullptr, inView.put()));
        check_hresult(d3d.device->CreateRenderTargetView(ownOut.get(), nullptr, ownTarget.put()));
        const Vulkan::Image a = vulkan.importTexture(in.get(), w, h), b = vulkan.importTexture(out.get(), w, h);
        commands = vulkan.record(a, b, w, h);
    }

    void throughVulkan(D3D& d3d, Vulkan& vulkan, ID3D11Texture2D* into)
    {
        d3d.context->CopyResource(in.get(), source.get());
        const std::uint64_t ready = ++d3d.value, done = ++d3d.value;
        check_hresult(d3d.context->Signal(d3d.fence.get(), ready));
        d3d.context->Flush();
        vulkan.submit(commands, ready, done);
        check_hresult(d3d.context->Wait(d3d.fence.get(), done));
        d3d.context->CopyResource(into, out.get());
    }

    // The same pass on D3D11 alone, to compare with.
    void throughD3D(D3D& d3d, ID3D11Texture2D* into)
    {
        d3d.context->CopyResource(in.get(), source.get());
        D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
        ID3D11RenderTargetView* target = ownTarget.get();
        ID3D11ShaderResourceView* input = inView.get();
        d3d.context->OMSetRenderTargets(1, &target, nullptr);
        d3d.context->RSSetViewports(1, &viewport);
        d3d.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        d3d.context->VSSetShader(d3d.vertex.get(), nullptr, 0);
        d3d.context->PSSetShader(d3d.pixel.get(), nullptr, 0);
        d3d.context->PSSetShaderResources(0, 1, &input);
        d3d.context->Draw(3, 0);
        ID3D11ShaderResourceView* none = nullptr;
        d3d.context->PSSetShaderResources(0, 1, &none);
        d3d.context->OMSetRenderTargets(0, nullptr, nullptr);
        d3d.context->CopyResource(into, ownOut.get());
    }

    void finish(D3D& d3d)
    {
        const std::uint64_t point = ++d3d.value;
        check_hresult(d3d.context->Signal(d3d.fence.get(), point));
        d3d.context->Flush();
        d3d.wait(point);
    }

    bool samePixels(D3D& d3d, Vulkan& vulkan)
    {
        throughVulkan(d3d, vulkan, last.get());
        const std::vector<std::uint8_t> a = d3d.read(last.get());
        throughD3D(d3d, last.get());
        const std::vector<std::uint8_t> b = d3d.read(last.get());
        int worst = 0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            worst = std::max(worst, std::abs(int(a[i]) - int(b[i])));
        }
        std::printf("%ux%u pixels: largest difference between Vulkan and D3D11 = %d of 255\n", width, height, worst);
        return worst <= 1;
    }

    // Time for a whole frame, from the CPU asking to the GPU finishing, one frame at a time.
    void time(D3D& d3d, Vulkan& vulkan)
    {
        LARGE_INTEGER frequency, start, end;
        QueryPerformanceFrequency(&frequency);
        std::vector<double> ms[2];
        for (int i = 0; i < 660; ++i)
        {
            const int way = (i / 30) % 2; // in turns, so that both see the same clock speeds
            QueryPerformanceCounter(&start);
            way ? throughVulkan(d3d, vulkan, last.get()) : throughD3D(d3d, last.get());
            finish(d3d);
            QueryPerformanceCounter(&end);
            if (i >= 60)
            {
                ms[way].push_back(1000.0 * double(end.QuadPart - start.QuadPart) / double(frequency.QuadPart));
            }
        }
        for (int way = 0; way < 2; ++way)
        {
            std::sort(ms[way].begin(), ms[way].end());
            std::printf("%ux%u %s: median %.3f ms, 95th percentile %.3f ms\n", width, height, way ? "via Vulkan" : "D3D11 only",
                        ms[way][ms[way].size() / 2], ms[way][ms[way].size() * 95 / 100]);
        }
    }
};

void pump(DWORD milliseconds)
{
    const ULONGLONG end = GetTickCount64() + milliseconds;
    while (GetTickCount64() < end)
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            DispatchMessageW(&message);
        }
        Sleep(10);
    }
}

// Shows Vulkan's picture in a window like the program's, over a red one, then reads the screen
// to see that the desktop shows through where it should and the mouse passes through.
bool overlay(D3D& d3d, Vulkan& vulkan, bool validate)
{
    constexpr int kWidth = 600, kHeight = 400, kLeft = 100, kTop = 100;
    WNDCLASSW red{};
    red.lpfnWndProc = DefWindowProcW;
    red.hInstance = GetModuleHandleW(nullptr);
    red.lpszClassName = L"bridge-behind";
    red.hbrBackground = CreateSolidBrush(RGB(255, 0, 0));
    RegisterClassW(&red);
    WNDCLASSW front = red;
    front.lpszClassName = L"bridge-front";
    front.hbrBackground = nullptr;
    RegisterClassW(&front);

    HWND behind = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, red.lpszClassName, L"", WS_POPUP | WS_VISIBLE, kLeft, kTop, kWidth, kHeight, nullptr,
                                  nullptr, red.hInstance, nullptr);
    HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW, front.lpszClassName,
                                  L"", WS_POPUP, kLeft, kTop, kWidth, kHeight, nullptr, nullptr, front.hInstance, nullptr);
    winrt::check_bool(behind && window);
    winrt::check_bool(SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA));

    // Asked of a window without the layered styles too, which is the kindest case for Vulkan.
    if (!validate)
    {
        vulkan.reportCompositeAlpha(behind, "a plain window");
        vulkan.reportCompositeAlpha(window, "the overlay window");
    }

    com_ptr<IDXGIFactory2> factory;
    check_hresult(d3d.adapter->GetParent(IID_PPV_ARGS(factory.put())));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = kWidth;
    desc.Height = kHeight;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    com_ptr<IDXGISwapChain1> swapChain;
    check_hresult(factory->CreateSwapChainForComposition(d3d.device.get(), &desc, nullptr, swapChain.put()));
    com_ptr<IDCompositionDevice> composition;
    com_ptr<IDCompositionTarget> target;
    com_ptr<IDCompositionVisual> visual;
    check_hresult(DCompositionCreateDevice(d3d.device.as<IDXGIDevice>().get(), IID_PPV_ARGS(composition.put())));
    check_hresult(composition->CreateTargetForHwnd(window, TRUE, target.put()));
    check_hresult(composition->CreateVisual(visual.put()));
    check_hresult(visual->SetContent(swapChain.get()));
    check_hresult(target->SetRoot(visual.get()));
    check_hresult(composition->Commit());

    Bridge bridge(d3d, vulkan, kWidth, kHeight);
    ShowWindow(window, SW_SHOWNA);
    for (int i = 0; i < 60; ++i)
    {
        com_ptr<ID3D11Texture2D> back;
        check_hresult(swapChain->GetBuffer(0, IID_PPV_ARGS(back.put())));
        bridge.throughVulkan(d3d, vulkan, back.get());
        check_hresult(swapChain->Present(1, 0));
        pump(1);
    }
    pump(500);

    HDC screen = GetDC(nullptr);
    bool right = true;
    const char* names[]{"opaque", "half", "clear"};
    for (int third = 0; third < 3; ++third)
    {
        const int x = kWidth / 6 + third * kWidth / 3, y = kHeight / 2;
        const COLORREF seen = GetPixel(screen, kLeft + x, kTop + y);
        const double alpha = third == 0 ? 1.0 : third == 1 ? 0.5 : 0.0;
        const int want[3]{int(alpha * ((x ^ y) & 255) + (1 - alpha) * 255), int(alpha * (y & 255)), int(alpha * (x & 255))};
        const int got[3]{GetRValue(seen), GetGValue(seen), GetBValue(seen)};
        bool near_ = true;
        for (int c = 0; c < 3; ++c)
        {
            near_ = near_ && std::abs(got[c] - want[c]) <= 4;
        }
        std::printf("on screen, %s third: (%d, %d, %d), expected (%d, %d, %d) %s\n", names[third], got[0], got[1], got[2], want[0], want[1], want[2],
                    near_ ? "ok" : "WRONG");
        right = right && near_;
    }
    ReleaseDC(nullptr, screen);
    const bool through = WindowFromPoint({kLeft + kWidth / 2, kTop + kHeight / 2}) == behind;
    std::printf("mouse passes through: %s\n", through ? "yes" : "NO");
    DestroyWindow(window);
    DestroyWindow(behind);
    return right && through;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const bool validate = argc > 1 && std::wstring(argv[1]) == L"--validate";
    try
    {
        D3D d3d;
        d3d.create();
        DXGI_ADAPTER_DESC adapter;
        check_hresult(d3d.adapter->GetDesc(&adapter));
        Vulkan vulkan;
        vulkan.create(adapter.AdapterLuid, validate);
        vulkan.importFence(d3d.fence.get());

        bool good = overlay(d3d, vulkan, validate);
        for (const auto [width, height] : {std::pair{1440u, 1080u}, std::pair{3840u, 2160u}})
        {
            Bridge bridge(d3d, vulkan, width, height);
            good = bridge.samePixels(d3d, vulkan) && good;
            if (!validate)
            {
                bridge.time(d3d, vulkan);
            }
        }
        if (validate)
        {
            std::printf("validation errors: %d\n", validationErrors);
        }
        std::printf(good && !validationErrors ? "result=PASS\n" : "result=FAIL\n");
        return good && !validationErrors ? 0 : 1;
    }
    catch (const winrt::hresult_error& error)
    {
        std::printf("FAILED: 0x%08x %ls\n", unsigned(error.code().value), error.message().c_str());
        return 1;
    }
}
