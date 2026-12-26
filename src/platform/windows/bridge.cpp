#include "platform/windows/bridge.h"

#include <vulkan/vulkan_win32.h>

using winrt::check_hresult;

namespace crt
{

void SharedTexture::create(ID3D11Device* device, const Gpu& gpu, std::uint32_t width, std::uint32_t height)
{
    reset();
    device_ = gpu.device;
    family_ = gpu.family;
    width_ = width;
    height_ = height;

    D3D11_TEXTURE2D_DESC desc{width,
                              height,
                              1,
                              1,
                              DXGI_FORMAT_B8G8R8A8_UNORM,
                              {1, 0},
                              D3D11_USAGE_DEFAULT,
                              D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET,
                              0,
                              D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE};
    check_hresult(device->CreateTexture2D(&desc, nullptr, texture_.put()));
    HANDLE handle = nullptr;
    check_hresult(texture_.as<IDXGIResource1>()->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handle));
    const winrt::handle closing{handle}; // the import does not take the handle over

    constexpr auto kind = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
    VkExternalMemoryImageCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, nullptr, kind};
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &external};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_B8G8R8A8_UNORM;
    info.extent = {width, height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    check(vkCreateImage(device_, &info, nullptr, &image_), "creating a shared image");

    auto properties = reinterpret_cast<PFN_vkGetMemoryWin32HandlePropertiesKHR>(vkGetDeviceProcAddr(device_, "vkGetMemoryWin32HandlePropertiesKHR"));
    VkMemoryWin32HandlePropertiesKHR allowed{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
    check(properties(device_, kind, handle, &allowed), "looking at a shared texture");
    VkMemoryRequirements wanted;
    vkGetImageMemoryRequirements(device_, image_, &wanted);
    VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, image_};
    VkImportMemoryWin32HandleInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR, &dedicated, kind, handle};
    VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &import, wanted.size,
                                  memoryType(gpu, wanted.memoryTypeBits & allowed.memoryTypeBits, 0)};
    check(vkAllocateMemory(device_, &allocate, nullptr, &memory_), "sharing a texture");
    check(vkBindImageMemory(device_, image_, memory_, 0), "binding a shared texture");

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = image_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = info.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(device_, &view, nullptr, &view_), "viewing a shared image");
}

void SharedTexture::reset()
{
    if (device_)
    {
        vkDestroyImageView(device_, view_, nullptr);
        vkDestroyImage(device_, image_, nullptr);
        vkFreeMemory(device_, memory_, nullptr);
    }
    device_ = VK_NULL_HANDLE;
    image_ = VK_NULL_HANDLE;
    memory_ = VK_NULL_HANDLE;
    view_ = VK_NULL_HANDLE;
    texture_ = nullptr;
    width_ = height_ = 0;
}

void SharedTexture::transfer(VkCommandBuffer commands, bool toVulkan) const
{
    if (!image_)
    {
        return; // nothing has been captured yet
    }
    VkImageMemoryBarrier move{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    move.oldLayout = move.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    move.srcQueueFamilyIndex = toVulkan ? VK_QUEUE_FAMILY_EXTERNAL : family_;
    move.dstQueueFamilyIndex = toVulkan ? family_ : VK_QUEUE_FAMILY_EXTERNAL;
    move.srcAccessMask = toVulkan ? 0 : VK_ACCESS_MEMORY_WRITE_BIT;
    move.dstAccessMask = toVulkan ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT : 0;
    move.image = image_;
    move.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &move);
}

SharedFence::~SharedFence()
{
    if (device_)
    {
        vkDestroySemaphore(device_, semaphore_, nullptr);
    }
}

void SharedFence::create(ID3D11Device* device, const Gpu& gpu)
{
    device_ = gpu.device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.put());
    context_ = context.as<ID3D11DeviceContext4>();
    winrt::com_ptr<ID3D11Device5> modern;
    check_hresult(device->QueryInterface(IID_PPV_ARGS(modern.put())));
    check_hresult(modern->CreateFence(0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(fence_.put())));
    HANDLE handle = nullptr;
    check_hresult(fence_->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &handle));
    const winrt::handle closing{handle};

    VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
    check(vkCreateSemaphore(device_, &info, nullptr, &semaphore_), "creating a semaphore");
    VkImportSemaphoreWin32HandleInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
    import.semaphore = semaphore_;
    import.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT; // Direct3D 11 fences are the same kind
    import.handle = handle;
    auto take = reinterpret_cast<PFN_vkImportSemaphoreWin32HandleKHR>(vkGetDeviceProcAddr(device_, "vkImportSemaphoreWin32HandleKHR"));
    check(take(device_, &import), "sharing the fence");
}

void SharedFence::run(Commands& commands)
{
    const std::uint64_t ready = ++value_, done = ++value_;
    check_hresult(context_->Signal(fence_.get(), ready));
    context_->Flush();
    commands.submit(semaphore_, ready, done);
    check_hresult(context_->Wait(fence_.get(), done));
}

} // namespace crt
