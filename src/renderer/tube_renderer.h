#ifndef CRTME_RENDERER_TUBE_RENDERER_H
#define CRTME_RENDERER_TUBE_RENDERER_H

//! The tube on the GPU: a picture that is already an image goes in, and the set showing it is drawn
//! into another. Nothing here knows of windows, capture or files.
#include <array>
#include <vector>

#include "core/frame_params.h"
#include "core/hdr_image.h"
#include "renderer/vulkan_device.h"

namespace crt
{

    //! The stretches of a frame that can be timed apart, in the order they run.
    enum class Stage
    {
        Source,
        Encode,
        Decode,
        Lines,
        Trails,
        Supply,
        Doming,
        BurnIn,
        HaloLight,
        HaloSpread,
        Surround,
        Face,
        BloomAcross,
        BloomDown,
        Tube,
        Overlay, //!< whatever the host draws over the tube
    };
    constexpr std::size_t kStages = std::size_t( Stage::Overlay ) + 1;

    //! Mean GPU milliseconds a frame of each stage. A stage that did not run is zero.
    struct StageTimes
    {
        std::array<double, kStages> m_ms{};
        int                         m_frames = 0; //!< how many the means are of
    };

    //! Where one frame comes from and goes to. The images are in the general layout.
    struct TubeTargets
    {
        VkImageView   m_picture       = VK_NULL_HANDLE; //!< the source
        VkImageView   m_pictureLinear = VK_NULL_HANDLE; //!< the same through an sRGB view, read as linear light
        float         m_pictureWidth  = 0;
        float         m_pictureHeight = 0;
        VkImageView   m_lettering     = VK_NULL_HANDLE; //!< the set's on-screen display, laid over the signal; may be null
        VkImageView   m_output        = VK_NULL_HANDLE;
        VkFormat      m_format        = VK_FORMAT_B8G8R8A8_SRGB;  //!< of the output: that, or four floats for linear light
        std::uint32_t m_width         = 0;
        std::uint32_t m_height        = 0;       //!< of the output
        GpuTimer*     m_timer         = nullptr; //!< if each stage is to be timed; it has been started

        //! Where the glow around the screen goes, if it is wanted: an image of the sRGB kind that stands
        //! for the whole monitor. The place is that of FrameLayoutParams::m_surround.
        VkImageView   m_surround       = VK_NULL_HANDLE;
        std::uint32_t m_surroundWidth  = 0;
        std::uint32_t m_surroundHeight = 0;
        float         m_surroundPlace[4]{};
    };

    //! One screen: it keeps what lasts from frame to frame (trails, supply, heat, burn-in).
    class TubeRenderer
    {
      public:
        //! commands receives the first uploads; it must have run before render() is next recorded.
        void create( const VulkanDevice& gpu, VkCommandBuffer commands, const ShaderLoader& shader, const HdrImage& room );
        //! Records one frame. The frame recorded before must have finished on the GPU.
        void render( VkCommandBuffer commands, const TubeTargets& targets, const TubeInput& input, const Tube& tube, const Settings& settings );

        double halationTotal() const
        {
            return m_halationTotal;
        }

        double halationTruncated() const
        {
            return m_halationTruncated;
        }

      private:
        void ensure( VkCommandBuffer commands, GpuImage& image, std::uint32_t width, std::uint32_t height, VkFormat format = VK_FORMAT_R16G16B16A16_SFLOAT );
        void pass( VkCommandBuffer commands, Stage stage, VkPipeline pipeline, VkImageView input, const GpuImage& output, VkImageView second = VK_NULL_HANDLE, VkImageView third = VK_NULL_HANDLE );
        void preparePanorama( VkCommandBuffer commands ); //!< on the card from the first time it is wanted
        void prepareGlass( VkCommandBuffer commands, const Tube& tube );
        //! Draws the stored mask again if anything it is worked out from has changed.
        void prepareMask( VkCommandBuffer commands, const FrameParams& p, std::uint32_t width, std::uint32_t height );

        VulkanDevice m_gpu;
        GpuTimer*    m_timer = nullptr; //!< of the frame being recorded
        PassSet      m_passes;

        //! Of the passes that fill large images: packed, and at high quality.
        VkPipeline m_linesPass[2][2]{}; //!< [performance mode][high quality]
        VkPipeline m_facePass[2][2]{};  //!< [performance mode][high quality]
        VkPipeline m_bloomAcrossPass[2]{};
        VkPipeline m_bloomDownPass[2]{};
        VkPipeline m_haloEmissionPass[2]{}; //!< the halation images are small, but take the same two formats
        VkPipeline m_haloPass[2]{};
        VkFormat   m_packedFormat = VK_FORMAT_UNDEFINED; //!< of the large and halation images, below high quality
        VkPipeline m_signalPass{};
        VkPipeline m_encodePass{};
        VkPipeline m_decodePass{};
        VkPipeline m_supplyPass{};
        VkPipeline m_trailPass{};
        VkPipeline m_domePass{};
        VkPipeline m_burnPass{};
        VkPipeline m_tubePass[2]{};     //!< [performance mode]
        VkPipeline m_disabledPass{}; //!< in place of the tube pass with the CRT effect off
        VkPipeline m_fixedMaskPass{};
        VkPipeline m_surroundGridPass{};
        VkPipeline m_surroundPass{};
        VkPipeline m_linearTubePass[2]{}; //!< to the screen's kind of image, and to floats
        VkPipeline m_linearDisabledPass{};

        GpuImage m_signal;
        GpuImage m_wire;
        GpuImage m_decoded;
        GpuImage m_lines;
        GpuImage m_haloEmission;
        GpuImage m_halo;
        GpuImage m_surroundGrid; //!< the picture's average light by patches
        GpuImage m_load[2];
        GpuImage m_trail[2];
        GpuImage m_dome[2];
        GpuImage m_burn[2];
        GpuImage m_fixedMask; //!< what the mask lets through at each output pixel
        GpuImage m_face;
        GpuImage m_spread[2]; //!< for bloom

        int      m_domeIndex  = 0;
        int      m_burnIndex  = 0;
        bool     m_domeFresh  = true;
        double   m_burnWaited = 0; //!< seconds of light not yet counted
        int      m_loadIndex  = 0;
        int      m_trailIndex = 0;

        GpuImage             m_kernel;
        GpuImage             m_panorama;
        GpuBuffer            m_kernelUpload;
        GpuBuffer            m_panoramaUpload;

        std::vector<std::uint16_t> m_roomPixels; //!< the panorama as half floats, until it is on the card
        std::uint32_t              m_roomWidth  = 0;
        std::uint32_t              m_roomHeight = 0;

        std::array<float, 6>  m_kernelShape{}; //!< what the kernel was worked out for
        std::array<float, 28> m_maskShape{};   //!< what the stored mask was worked out for
        float                m_roomMean          = 1;
        double               m_halationTotal     = 0;
        double               m_halationTruncated = 0;
    };

} // namespace crt

#endif // CRTME_RENDERER_TUBE_RENDERER_H
