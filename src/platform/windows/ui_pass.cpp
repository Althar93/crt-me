#include "platform/windows/ui_pass.h"

#include "platform/windows/screen_renderer.h"

namespace crt
{

namespace
{

// Layout must match the cbuffer in shaders/ui/overlay.slang.
struct UiParams
{
    float target[4];
    float style[4];
    float state[4];
    float lens[4];
    float label[4];
    float flags[4];
    float chart[4];
};

} // namespace

void UiPass::create(const Gpu& gpu, VkCommandBuffer commands, const ShaderLoader& shader)
{
    passes_.create(gpu, commands, sizeof(UiParams));
    pipeline_ = passes_.pipeline(shader, "vsOverlay", "overlayMain", VK_FORMAT_B8G8R8A8_UNORM, true);
    linearPipeline_ = passes_.pipeline(shader, "vsOverlay", "overlayMain", VK_FORMAT_R32G32B32A32_SFLOAT, true);
}

void UiPass::draw(VkCommandBuffer commands, const View& view, VkImageView label, VkImageView chart, VkImageView output, VkFormat format, std::uint32_t width, std::uint32_t height)
{
    const bool marked = view.testPattern || view.borderWidth > 0 || view.outline > 0 || view.separateFrames || view.buttons > 0 || view.lens[2] > 0 || view.chart[2] > 0;
    if (!marked)
    {
        return;
    }
    const UiParams p{{float(width), float(height), view.borderWidth, view.testPattern ? 1.0f : 0.0f},
                     {view.outline, float(view.activeZone), view.uiScale, view.separateFrames ? 1.0f : 0.0f},
                     {view.frameOpacity, view.buttons, view.full ? 1.0f : 0.0f, float(view.trueSize)},
                     {view.lens[0], view.lens[1], view.lens[2], view.magnify ? 1.0f : 0.0f},
                     {view.label[0], view.label[1], view.label[2], view.label[3]},
                     {view.readout ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f},
                     {view.chart[0], view.chart[1], view.chart[2], view.chart[3]}};
    passes_.constants(commands, &p);
    passes_.bind(0, view.label[2] > 0 ? label : VK_NULL_HANDLE);
    passes_.bind(1, view.chart[2] > 0 ? chart : VK_NULL_HANDLE);
    passes_.draw(commands, format == VK_FORMAT_B8G8R8A8_UNORM ? pipeline_ : linearPipeline_, output, width, height);
    barrier(commands);
}

} // namespace crt
