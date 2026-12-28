#include "app/ui_pass.h"

namespace crt
{

    namespace
    {

        // Layout must match the cbuffer in shaders/ui/overlay.slang.
        struct UiParams
        {
            float m_target[4];
            float m_style[4];
            float m_state[4];
            float m_lens[4];
            float m_label[4];
            float m_flags[4];
            float m_chart[4];
        };

    } // namespace

    void UiPass::create( const VulkanDevice& gpu, VkCommandBuffer commands, const ShaderLoader& shader )
    {
        m_passes.create( gpu, commands, sizeof( UiParams ) );
        m_pipeline       = m_passes.pipeline( shader, "vsOverlay", "overlayMain", VK_FORMAT_B8G8R8A8_SRGB, true );
        m_linearPipeline = m_passes.pipeline( shader, "vsOverlay", "overlayMain", VK_FORMAT_R32G32B32A32_SFLOAT, true );
    }

    void UiPass::draw( VkCommandBuffer commands, const View& view, VkImageView label, VkImageView chart, VkImageView output, VkFormat format,
                       std::uint32_t width, std::uint32_t height )
    {
        const bool marked = view.m_testPattern || view.m_borderWidth > 0 || view.m_outline > 0 || view.m_separateFrames || view.m_buttons > 0 ||
                            view.m_lens[2] > 0 || view.m_chart[2] > 0;
        if ( !marked )
        {
            return;
        }
        const UiParams p{ { float( width ), float( height ), view.m_borderWidth, view.m_testPattern ? 1.0f : 0.0f },
                          { view.m_outline, float( view.m_activeZone ), view.m_uiScale, view.m_separateFrames ? 1.0f : 0.0f },
                          { view.m_frameOpacity, view.m_buttons, view.m_full ? 1.0f : 0.0f, float( view.m_trueSize ) },
                          { view.m_lens[0], view.m_lens[1], view.m_lens[2], view.m_magnify ? 1.0f : 0.0f },
                          { view.m_label[0], view.m_label[1], view.m_label[2], view.m_label[3] },
                          { view.m_readout ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f },
                          { view.m_chart[0], view.m_chart[1], view.m_chart[2], view.m_chart[3] } };
        m_passes.constants( commands, &p );
        m_passes.bind( 0, view.m_label[2] > 0 ? label : VK_NULL_HANDLE );
        m_passes.bind( 1, view.m_chart[2] > 0 ? chart : VK_NULL_HANDLE );
        m_passes.draw( commands, format == VK_FORMAT_B8G8R8A8_SRGB ? m_pipeline : m_linearPipeline, output, width, height );
        barrier( commands );
    }

} // namespace crt
