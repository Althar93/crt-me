#pragma once
// The little of Vulkan the renderer is built from: a device someone else made, images, memory,
// command buffers, and passes that each draw one full-screen triangle. No OS code.
#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace crt
{

// The device to work on. Whoever makes it (createGpu, or a host of the library) owns it.
struct Gpu
{
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t family = 0;
};

// Gives the SPIR-V of a shader, by the name of its entry point.
using ShaderLoader = std::function<std::vector<char>(const char* entry)>;

// Throws std::runtime_error saying what failed.
void check(VkResult result, const char* what);

std::uint32_t memoryType(const Gpu& gpu, std::uint32_t allowed, VkMemoryPropertyFlags wanted);

// Makes everything written so far visible to what comes after.
void barrier(VkCommandBuffer commands);

// An image with its memory and view. It is used in the general layout throughout, which keeps the
// passes free of layout bookkeeping.
class GpuImage
{
  public:
    GpuImage() = default;
    GpuImage(const GpuImage&) = delete;
    GpuImage& operator=(const GpuImage&) = delete;
    ~GpuImage()
    {
        reset();
    }

    // commands receives the move into the general layout and a clear to transparent black.
    void create(const Gpu& gpu, VkCommandBuffer commands, std::uint32_t width, std::uint32_t height, VkFormat format);
    void reset();

    // Records a copy of tightly packed pixels into the image. from must outlive the commands.
    void copyFrom(VkCommandBuffer commands, VkBuffer from);
    void copyTo(VkCommandBuffer commands, VkBuffer to) const;

    VkImage image() const
    {
        return image_;
    }
    VkImageView view() const
    {
        return view_;
    }
    VkFormat format() const
    {
        return format_;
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
    VkDevice device_ = VK_NULL_HANDLE;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    std::uint32_t width_ = 0, height_ = 0;
};

// A buffer the CPU can see, for carrying pixels to and from images.
class GpuBuffer
{
  public:
    GpuBuffer() = default;
    GpuBuffer(const GpuBuffer&) = delete;
    GpuBuffer& operator=(const GpuBuffer&) = delete;
    ~GpuBuffer()
    {
        reset();
    }

    void create(const Gpu& gpu, VkDeviceSize size, VkBufferUsageFlags usage, bool deviceLocal = false);
    void reset();

    VkBuffer buffer() const
    {
        return buffer_;
    }
    void* data() const
    {
        return data_;
    } // null for a device-local buffer

  private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    void* data_ = nullptr;
};

// One command buffer and the fence that says it has run. One lot of work at a time.
class Commands
{
  public:
    Commands() = default;
    Commands(const Commands&) = delete;
    Commands& operator=(const Commands&) = delete;
    ~Commands();

    void create(const Gpu& gpu);
    // Waits for the last lot to have run, then starts recording.
    VkCommandBuffer begin();
    // Ends recording and queues it, between two points of a timeline semaphore if one is given.
    void submit(VkSemaphore timeline = VK_NULL_HANDLE, std::uint64_t after = 0, std::uint64_t done = 0);
    void wait();

  private:
    Gpu gpu_;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkCommandBuffer commands_ = VK_NULL_HANDLE;
    VkFence fence_ = VK_NULL_HANDLE;
    bool queued_ = false;
};

// Times the stretches of a command buffer on the GPU: each mark closes the stretch since the one
// before and counts it to a numbered row.
class GpuTimer
{
  public:
    GpuTimer() = default;
    GpuTimer(const GpuTimer&) = delete;
    GpuTimer& operator=(const GpuTimer&) = delete;
    ~GpuTimer();

    // marks: the most there will be in one command buffer.
    void create(const Gpu& gpu, std::uint32_t marks);
    void start(VkCommandBuffer commands);
    void mark(VkCommandBuffer commands, std::uint32_t row);
    // Adds each row's milliseconds to total. The commands must have run. False if nothing was
    // timed since the last read.
    bool read(std::span<double> total);

  private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueryPool pool_ = VK_NULL_HANDLE;
    std::vector<std::uint32_t> rows_; // of the marks made
    std::uint32_t capacity_ = 0;
    double tick_ = 0; // milliseconds
};

// A set of shaders that are handed their values the same way: one block of constants, a few
// textures in numbered slots and one sampler, all clamped and linear.
class PassSet
{
  public:
    static constexpr std::uint32_t kSlots = 10;

    PassSet() = default;
    PassSet(const PassSet&) = delete;
    PassSet& operator=(const PassSet&) = delete;
    ~PassSet();

    // commands receives the setting up of the blank image that stands in for empty slots.
    void create(const Gpu& gpu, VkCommandBuffer commands, std::size_t constantBytes);

    // blend: lays the result, premultiplied, over what is there.
    VkPipeline pipeline(const ShaderLoader& shader, const char* vertex, const char* fragment, VkFormat format, bool blend = false);

    void constants(VkCommandBuffer commands, const void* data);
    // What a slot holds until it is bound again; a null view reads as zero.
    void bind(std::uint32_t slot, VkImageView view)
    {
        bound_[slot] = view;
    }
    void draw(VkCommandBuffer commands, VkPipeline pipeline, VkImageView target, std::uint32_t width, std::uint32_t height);

  private:
    Gpu gpu_;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::vector<VkPipeline> pipelines_;
    GpuBuffer constants_;
    std::size_t constantBytes_ = 0;
    GpuImage blank_;
    std::array<VkImageView, kSlots> bound_{};
    PFN_vkCmdPushDescriptorSetKHR push_ = nullptr;
};

} // namespace crt
