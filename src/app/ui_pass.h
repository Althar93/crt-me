#ifndef CRTME_APP_UI_PASS_H
#define CRTME_APP_UI_PASS_H
//! Draws the program's own marks over the tube's picture: handles, frames, buttons and the like
//! (shaders/ui/overlay.slang).
#include "app/view.h"
#include "renderer/vulkan_device.h"

namespace crt
{

    class UiPass
    {
      public:
        //! commands receives the first uploads.
        void create( const VulkanDevice& gpu, VkCommandBuffer commands, const ShaderLoader& shader );
        //! label is the hovered button's name and chart the benchmark's, drawn where View::m_label and
        //! View::m_chart say; either may be null. The output is
        //! of the screen's kind of image, or four floats.
        void draw( VkCommandBuffer commands, const View& view, VkImageView label, VkImageView chart, VkImageView output, VkFormat format, std::uint32_t width,
                   std::uint32_t height );

      private:
        PassSet    m_passes;
        VkPipeline m_pipeline{};
        VkPipeline m_linearPipeline{};
    };

} // namespace crt

#endif // CRTME_APP_UI_PASS_H
