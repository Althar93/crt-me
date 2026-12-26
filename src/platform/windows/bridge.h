#pragma once
// Where Direct3D 11, which Windows hands us captured frames and takes finished ones through, meets
// the Vulkan renderer: textures both can see, and a fence that says whose turn it is.
#include <d3d11_4.h>
#include <winrt/base.h>

#include <cstdint>

#include "renderer/gpu.h"

namespace crt
{

// A BGRA texture made in Direct3D and seen by Vulkan as the same memory.
class SharedTexture
{
  public:
    SharedTexture() = default;
    SharedTexture(const SharedTexture&) = delete;
    SharedTexture& operator=(const SharedTexture&) = delete;
    ~SharedTexture()
    {
        reset();
    }

    void create(ID3D11Device* device, const Gpu& gpu, std::uint32_t width, std::uint32_t height);
    void reset();
    // Takes the image over from Direct3D before using it, and hands it back afterwards.
    void acquire(VkCommandBuffer commands) const
    {
        transfer(commands, true);
    }
    void release(VkCommandBuffer commands) const
    {
        transfer(commands, false);
    }

    ID3D11Texture2D* texture() const
    {
        return texture_.get();
    }
    VkImageView view() const
    {
        return view_;
    }
    std::uint32_t width() const
    {
        return width_;
    }
    std::uint32_t height() const
    {
        return height_;
    }

  private:
    void transfer(VkCommandBuffer commands, bool toVulkan) const;

    winrt::com_ptr<ID3D11Texture2D> texture_;
    VkDevice device_ = VK_NULL_HANDLE;
    std::uint32_t family_ = 0;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    std::uint32_t width_ = 0, height_ = 0;
};

// One fence, a timeline to both sides.
class SharedFence
{
  public:
    SharedFence() = default;
    SharedFence(const SharedFence&) = delete;
    SharedFence& operator=(const SharedFence&) = delete;
    ~SharedFence();

    void create(ID3D11Device* device, const Gpu& gpu);

    // Queues the Vulkan commands after everything Direct3D has been given so far, and makes what
    // Direct3D is given next wait for them.
    void run(Commands& commands);

  private:
    winrt::com_ptr<ID3D11DeviceContext4> context_;
    winrt::com_ptr<ID3D11Fence> fence_;
    VkDevice device_ = VK_NULL_HANDLE;
    VkSemaphore semaphore_ = VK_NULL_HANDLE;
    std::uint64_t value_ = 0; // the last point of the fence handed out
};

} // namespace crt
