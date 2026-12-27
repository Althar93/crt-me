#include "renderer/gpu.h"

#include <stdexcept>
#include <string>

namespace crt
{

namespace
{

constexpr VkImageSubresourceRange kWhole{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

VkShaderModule shaderModule(VkDevice device, const std::vector<char>& code)
{
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size();
    info.pCode = reinterpret_cast<const std::uint32_t*>(code.data());
    VkShaderModule made;
    check(vkCreateShaderModule(device, &info, nullptr, &made), "loading a shader");
    return made;
}

} // namespace

void check(VkResult result, const char* what)
{
    if (result != VK_SUCCESS)
    {
        throw std::runtime_error(std::string("Vulkan failed at ") + what + " (" + std::to_string(int(result)) + ")");
    }
}

std::uint32_t memoryType(const Gpu& gpu, std::uint32_t allowed, VkMemoryPropertyFlags wanted)
{
    VkPhysicalDeviceMemoryProperties memory;
    vkGetPhysicalDeviceMemoryProperties(gpu.physical, &memory);
    for (std::uint32_t type = 0; type < memory.memoryTypeCount; ++type)
    {
        if ((allowed & (1u << type)) && (memory.memoryTypes[type].propertyFlags & wanted) == wanted)
        {
            return type;
        }
    }
    throw std::runtime_error("The graphics card has no memory of the kind needed");
}

void barrier(VkCommandBuffer commands)
{
    VkMemoryBarrier memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    memory.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    memory.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &memory, 0, nullptr, 0, nullptr);
}

void GpuImage::create(const Gpu& gpu, VkCommandBuffer commands, std::uint32_t width, std::uint32_t height, VkFormat format)
{
    reset();
    device_ = gpu.device;
    width_ = width;
    height_ = height;
    format_ = format;

    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {width, height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    check(vkCreateImage(device_, &info, nullptr, &image_), "creating an image");

    VkMemoryRequirements wanted;
    vkGetImageMemoryRequirements(device_, image_, &wanted);
    VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, wanted.size,
                                  memoryType(gpu, wanted.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    check(vkAllocateMemory(device_, &allocate, nullptr, &memory_), "getting memory for an image");
    check(vkBindImageMemory(device_, image_, memory_, 0), "giving an image its memory");

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = image_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = kWhole;
    check(vkCreateImageView(device_, &view, nullptr, &view_), "creating an image view");

    VkImageMemoryBarrier move{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    move.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    move.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    move.srcQueueFamilyIndex = move.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    move.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    move.image = image_;
    move.subresourceRange = kWhole;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &move);
    const VkClearColorValue black{};
    vkCmdClearColorImage(commands, image_, VK_IMAGE_LAYOUT_GENERAL, &black, 1, &kWhole);
    barrier(commands);
}

void GpuImage::reset()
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
    width_ = height_ = 0;
}

void GpuImage::copyFrom(VkCommandBuffer commands, VkBuffer from)
{
    const VkBufferImageCopy all{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {width_, height_, 1}};
    vkCmdCopyBufferToImage(commands, from, image_, VK_IMAGE_LAYOUT_GENERAL, 1, &all);
    barrier(commands);
}

void GpuImage::copyTo(VkCommandBuffer commands, VkBuffer to) const
{
    barrier(commands);
    const VkBufferImageCopy all{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {width_, height_, 1}};
    vkCmdCopyImageToBuffer(commands, image_, VK_IMAGE_LAYOUT_GENERAL, to, 1, &all);
    barrier(commands);
}

void GpuBuffer::create(const Gpu& gpu, VkDeviceSize size, VkBufferUsageFlags usage, bool deviceLocal)
{
    reset();
    device_ = gpu.device;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    check(vkCreateBuffer(device_, &info, nullptr, &buffer_), "creating a buffer");
    VkMemoryRequirements wanted;
    vkGetBufferMemoryRequirements(device_, buffer_, &wanted);
    const VkMemoryPropertyFlags kind =
        deviceLocal ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, wanted.size, memoryType(gpu, wanted.memoryTypeBits, kind)};
    check(vkAllocateMemory(device_, &allocate, nullptr, &memory_), "getting memory for a buffer");
    check(vkBindBufferMemory(device_, buffer_, memory_, 0), "giving a buffer its memory");
    if (!deviceLocal)
    {
        check(vkMapMemory(device_, memory_, 0, VK_WHOLE_SIZE, 0, &data_), "mapping a buffer");
    }
}

void GpuBuffer::reset()
{
    if (device_)
    {
        vkDestroyBuffer(device_, buffer_, nullptr);
        vkFreeMemory(device_, memory_, nullptr);
    }
    device_ = VK_NULL_HANDLE;
    buffer_ = VK_NULL_HANDLE;
    memory_ = VK_NULL_HANDLE;
    data_ = nullptr;
}

Commands::~Commands()
{
    if (pool_)
    {
        wait();
        vkDestroyFence(gpu_.device, fence_, nullptr);
        vkDestroyCommandPool(gpu_.device, pool_, nullptr);
    }
}

void Commands::create(const Gpu& gpu)
{
    gpu_ = gpu;
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, gpu.family};
    check(vkCreateCommandPool(gpu.device, &pool, nullptr, &pool_), "creating a command pool");
    VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    check(vkAllocateCommandBuffers(gpu.device, &allocate, &commands_), "creating a command buffer");
    VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    check(vkCreateFence(gpu.device, &fence, nullptr, &fence_), "creating a fence");
}

VkCommandBuffer Commands::begin()
{
    wait();
    VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(commands_, &info), "starting to record");
    return commands_;
}

void Commands::submit(VkSemaphore timeline, std::uint64_t after, std::uint64_t done)
{
    check(vkEndCommandBuffer(commands_), "recording");
    VkTimelineSemaphoreSubmitInfo values{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
    values.waitSemaphoreValueCount = values.signalSemaphoreValueCount = 1;
    values.pWaitSemaphoreValues = &after;
    values.pSignalSemaphoreValues = &done;
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    info.commandBufferCount = 1;
    info.pCommandBuffers = &commands_;
    if (timeline)
    {
        info.pNext = &values;
        info.waitSemaphoreCount = info.signalSemaphoreCount = 1;
        info.pWaitSemaphores = info.pSignalSemaphores = &timeline;
        info.pWaitDstStageMask = &stage;
    }
    check(vkResetFences(gpu_.device, 1, &fence_), "resetting a fence");
    check(vkQueueSubmit(gpu_.queue, 1, &info, fence_), "submitting work");
    queued_ = true;
}

void Commands::wait()
{
    if (queued_)
    {
        check(vkWaitForFences(gpu_.device, 1, &fence_, VK_TRUE, UINT64_MAX), "waiting for the graphics card");
        queued_ = false;
    }
}

GpuTimer::~GpuTimer()
{
    if (device_)
    {
        vkDestroyQueryPool(device_, pool_, nullptr);
    }
}

void GpuTimer::create(const Gpu& gpu, std::uint32_t marks)
{
    device_ = gpu.device;
    capacity_ = marks + 1; // and the start
    VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, capacity_};
    check(vkCreateQueryPool(device_, &info, nullptr, &pool_), "creating a timer");
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(gpu.physical, &properties);
    tick_ = properties.limits.timestampPeriod * 1e-6;
}

void GpuTimer::start(VkCommandBuffer commands)
{
    rows_.clear();
    vkCmdResetQueryPool(commands, pool_, 0, capacity_);
    vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool_, 0);
}

void GpuTimer::mark(VkCommandBuffer commands, std::uint32_t row)
{
    if (rows_.size() + 1 < capacity_)
    {
        rows_.push_back(row);
        vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool_, std::uint32_t(rows_.size()));
    }
}

bool GpuTimer::read(std::span<double> total)
{
    if (rows_.empty())
    {
        return false;
    }
    std::vector<std::uint64_t> ticks(rows_.size() + 1);
    check(vkGetQueryPoolResults(device_, pool_, 0, std::uint32_t(ticks.size()), ticks.size() * sizeof(ticks[0]), ticks.data(), sizeof(ticks[0]),
                                VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT),
          "reading the timer");
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        total[rows_[i]] += double(ticks[i + 1] - ticks[i]) * tick_;
    }
    rows_.clear();
    return true;
}

PassSet::~PassSet()
{
    if (!gpu_.device)
    {
        return;
    }
    for (VkPipeline pipeline : pipelines_)
    {
        vkDestroyPipeline(gpu_.device, pipeline, nullptr);
    }
    vkDestroySampler(gpu_.device, sampler_, nullptr);
    vkDestroyPipelineLayout(gpu_.device, layout_, nullptr);
    vkDestroyDescriptorSetLayout(gpu_.device, setLayout_, nullptr);
}

void PassSet::create(const Gpu& gpu, VkCommandBuffer commands, std::size_t constantBytes)
{
    gpu_ = gpu;
    constantBytes_ = constantBytes;
    push_ = reinterpret_cast<PFN_vkCmdPushDescriptorSetKHR>(vkGetDeviceProcAddr(gpu.device, "vkCmdPushDescriptorSetKHR"));

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.maxLod = VK_LOD_CLAMP_NONE;
    check(vkCreateSampler(gpu.device, &sampler, nullptr, &sampler_), "creating the sampler");

    // The numbers are those the shaders are compiled with: constants at 0, textures from 1, the
    // sampler at 16.
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    bindings.push_back({0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_ALL_GRAPHICS, nullptr});
    for (std::uint32_t slot = 0; slot < kSlots; ++slot)
    {
        bindings.push_back({1 + slot, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    }
    bindings.push_back({16, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    set.bindingCount = std::uint32_t(bindings.size());
    set.pBindings = bindings.data();
    check(vkCreateDescriptorSetLayout(gpu.device, &set, nullptr, &setLayout_), "creating the set layout");
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &setLayout_;
    check(vkCreatePipelineLayout(gpu.device, &layout, nullptr, &layout_), "creating the pipeline layout");

    constants_.create(gpu, constantBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    blank_.create(gpu, commands, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT);
}

VkPipeline PassSet::pipeline(const ShaderLoader& shader, const char* vertex, const char* fragment, VkFormat format, bool blend)
{
    VkPipelineShaderStageCreateInfo stages[2]{{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = shaderModule(gpu_.device, shader(vertex));
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = shaderModule(gpu_.device, shader(fragment));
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
    write.blendEnable = blend;
    write.srcColorBlendFactor = write.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    write.dstColorBlendFactor = write.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blending.attachmentCount = 1;
    blending.pAttachments = &write;
    const VkDynamicState changing[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = changing;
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
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = layout_;
    VkPipeline made;
    check(vkCreateGraphicsPipelines(gpu_.device, VK_NULL_HANDLE, 1, &info, nullptr, &made), "creating a pipeline");
    pipelines_.push_back(made);
    vkDestroyShaderModule(gpu_.device, stages[0].module, nullptr);
    vkDestroyShaderModule(gpu_.device, stages[1].module, nullptr);
    return made;
}

void PassSet::constants(VkCommandBuffer commands, const void* data)
{
    barrier(commands); // the pass before may still be reading the last ones
    vkCmdUpdateBuffer(commands, constants_.buffer(), 0, constantBytes_, data);
    barrier(commands);
}

void PassSet::draw(VkCommandBuffer commands, VkPipeline pipeline, VkImageView target, std::uint32_t width, std::uint32_t height)
{
    VkRenderingAttachmentInfo colour{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    colour.imageView = target;
    colour.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    colour.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, {width, height}};
    rendering.layerCount = rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &colour;

    const VkDescriptorBufferInfo block{constants_.buffer(), 0, VK_WHOLE_SIZE};
    std::array<VkDescriptorImageInfo, kSlots> images{};
    const VkDescriptorImageInfo sampler{sampler_, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    std::array<VkWriteDescriptorSet, kSlots + 2> writes{};
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &block};
    for (std::uint32_t slot = 0; slot < kSlots; ++slot)
    {
        images[slot] = {VK_NULL_HANDLE, bound_[slot] ? bound_[slot] : blank_.view(), VK_IMAGE_LAYOUT_GENERAL};
        writes[1 + slot] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 1 + slot, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &images[slot]};
    }
    writes[kSlots + 1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 16, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, &sampler};

    barrier(commands);
    vkCmdBeginRendering(commands, &rendering);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    push_(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, std::uint32_t(writes.size()), writes.data());
    const VkViewport viewport{0, 0, float(width), float(height), 0, 1};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &rendering.renderArea);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRendering(commands);
}

} // namespace crt
