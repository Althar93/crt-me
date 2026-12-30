#include "renderer/tube_renderer.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <bit>
#include <cmath>
#include <cstring>

namespace crt
{

    namespace
    {
        //! The nearest 16-bit float to a value that is not negative; brighter than it holds is held to its most.
        std::uint16_t toHalf( float value )
        {
            value = std::clamp( value, 0.0f, 65504.0f );
            if ( value < 0x1p-14f ) // too small for an exponent: counted in steps of 2^-24
            {
                return std::uint16_t( std::lrint( value * 0x1p24f ) );
            }
            // Rounded at the last bit kept, and the exponent moved from a bias of 127 to one of 15.
            return std::uint16_t( ( std::bit_cast<std::uint32_t>( value ) + 0x1000u - 0x38000000u ) >> 13 );
        }
    } // namespace

    void TubeRenderer::create( const VulkanDevice& gpu, VkCommandBuffer commands, const ShaderLoader& shader, const HdrImage& room )
    {
        m_gpu = gpu;
        m_passes.create( gpu, commands, sizeof( FrameParams ) );

        const std::pair<const char*, VkPipeline*> passes[]
        {
            { "signalMain", &m_signalPass },      
            { "encodeMain", &m_encodePass }, 
            { "decodeMain", &m_decodePass },
            { "supplyMain", &m_supplyPass },      
            { "trailMain", &m_trailPass },   
            { "domeMain", &m_domePass },
            { "burnMain", &m_burnPass },
            { "surroundGridMain", &m_surroundGridPass }
        };

        for ( const std::pair<const char*, VkPipeline*>& pass : passes )
        {
            *pass.second = m_passes.pipeline( shader, "vsMain", pass.first, VK_FORMAT_R16G16B16A16_SFLOAT );
        }

        // Three channels of 11, 11 and 10 bits in four bytes, where the card can draw to that.
        VkFormatProperties packed{};
        vkGetPhysicalDeviceFormatProperties( gpu.m_physical, VK_FORMAT_B10G11R11_UFLOAT_PACK32, &packed );
        constexpr VkFormatFeatureFlags kNeeded = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        m_packedFormat = ( packed.optimalTilingFeatures & kNeeded ) == kNeeded ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT;

        const std::pair<const char*, VkPipeline*> large[]
        { 
            { "linesMain", m_linesPass[0] },
            { "linesMainFast", m_linesPass[1] },
            { "faceMain", m_facePass[0] },
            { "faceMainFast", m_facePass[1] },
            { "bloomAcrossMain", m_bloomAcrossPass },
            { "bloomDownMain", m_bloomDownPass },
            { "haloEmissionMain", m_haloEmissionPass },
            { gpu.m_float16 ? "haloMainHalf" : "haloMain", m_haloPass } // the same blur, in half or full precision
        };

        for ( const std::pair<const char*, VkPipeline*>& pass : large )
        {
            pass.second[0] = m_passes.pipeline( shader, "vsMain", pass.first, m_packedFormat );
            pass.second[1] = m_passes.pipeline( shader, "vsMain", pass.first, VK_FORMAT_R16G16B16A16_SFLOAT );
        }

        m_surroundPass          = m_passes.pipeline( shader, "vsMain", "surroundMain", VK_FORMAT_B8G8R8A8_SRGB );
        m_fixedMaskPass         = m_passes.pipeline( shader, "vsMain", "fixedMaskMain", VK_FORMAT_R16G16B16A16_SFLOAT );
        for ( int fast = 0; fast < 2; ++fast )
        {
            const char* entry      = fast ? "tubeMainFast" : "tubeMain";
            m_tubePass[fast]       = m_passes.pipeline( shader, "vsMain", entry, VK_FORMAT_B8G8R8A8_SRGB );
            m_linearTubePass[fast] = m_passes.pipeline( shader, "vsMain", entry, VK_FORMAT_R32G32B32A32_SFLOAT );
        }
        m_disabledPass          = m_passes.pipeline( shader, "vsMain", "tubeMainDisabled", VK_FORMAT_B8G8R8A8_SRGB );
        m_linearDisabledPass    = m_passes.pipeline( shader, "vsMain", "tubeMainDisabled", VK_FORMAT_R32G32B32A32_SFLOAT );

        // Kept in ordinary memory until the room is first lit. Half floats hold a Radiance picture's
        // eight bits of precision, and take half the memory.
        m_roomPixels.resize( room.m_rgba.size() );
        std::transform( room.m_rgba.begin(), room.m_rgba.end(), m_roomPixels.begin(), toHalf );
        m_roomWidth  = std::uint32_t( room.m_width );
        m_roomHeight = std::uint32_t( room.m_height );
        m_roomMean = room.m_meanLuminance;
    }

    void TubeRenderer::preparePanorama( VkCommandBuffer commands )
    {
        if ( m_panorama.image() )
        {
            return;
        }
        const std::size_t bytes = m_roomPixels.size() * sizeof( std::uint16_t );
        m_panoramaUpload.create( m_gpu, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT );
        std::memcpy( m_panoramaUpload.data(), m_roomPixels.data(), bytes );
        m_panorama.create( m_gpu, commands, m_roomWidth, m_roomHeight, VK_FORMAT_R16G16B16A16_SFLOAT );
        m_panorama.copyFrom( commands, m_panoramaUpload.buffer() );
        m_roomPixels = {};
    }

    void TubeRenderer::prepareGlass( VkCommandBuffer commands, const Tube& tube )
    {
        const std::array<float, 6> shape{ tube.m_widthMm, tube.m_heightMm, tube.m_thicknessMm, tube.m_index, tube.m_transmission, tube.m_phosphorAlbedo };
        if ( m_kernel.image() && shape == m_kernelShape )
        {
            return;
        }
        m_kernelShape           = shape;
        const HalationKernel kernel = halationKernel( tube, tube.m_widthMm / kHaloWidth, tube.m_heightMm / kHaloHeight, kHaloRadius );
        m_halationTotal         = kernel.m_total;
        m_halationTruncated     = kernel.m_truncated;
        // The blur takes the emission in blocks of two by two texels (08_halation.slang), from
        // -kHaloRadius across and down; the last reaches one past the kernel, where it is nothing.
        constexpr int kBlocks = kHaloRadius + 1;
        const std::function<float( int, int )> at = [&kernel]( int dx, int dy ) -> float
        {
            const int x = std::abs( dx );
            const int y = std::abs( dy );
            return x > kHaloRadius || y > kHaloRadius ? 0.0f : kernel.m_value[std::size_t( y * kBlocks + x )];
        };
        std::vector<std::uint16_t> halves( std::size_t( kBlocks ) * kBlocks * 4 );
        std::size_t                next = 0;
        for ( int j = 0; j < kBlocks; ++j )
        {
            for ( int i = 0; i < kBlocks; ++i )
            {
                const int   x     = 2 * i - kHaloRadius;
                const int   y     = 2 * j - kHaloRadius;
                const float right = at( x + 1, y ) + at( x + 1, y + 1 );
                const float below = at( x, y + 1 ) + at( x + 1, y + 1 );
                const float total = at( x, y ) + at( x + 1, y ) + below;
                halves[next++]    = toHalf( total > 0 ? right / total : 0.5f );
                halves[next++]    = toHalf( total > 0 ? below / total : 0.5f );
                halves[next++]    = toHalf( total * kHaloKernelScale );
                halves[next++]    = 0;
            }
        }
        const std::size_t bytes = halves.size() * sizeof( std::uint16_t );
        m_kernelUpload.create( m_gpu, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT );
        std::memcpy( m_kernelUpload.data(), halves.data(), bytes );
        m_kernel.create( m_gpu, commands, kBlocks, kBlocks, VK_FORMAT_R16G16B16A16_SFLOAT );
        m_kernel.copyFrom( commands, m_kernelUpload.buffer() );
    }

    void TubeRenderer::ensure( VkCommandBuffer commands, GpuImage& image, std::uint32_t width, std::uint32_t height, VkFormat format )
    {
        if ( image.image() && image.width() == width && image.height() == height && image.format() == format )
        {
            return;
        }
        // Cleared as it is made: the supply and trail images are read before they are first written.
        image.create( m_gpu, commands, width, height, format );
    }

    void TubeRenderer::pass( VkCommandBuffer commands, Stage stage, VkPipeline pipeline, VkImageView input, const GpuImage& output, VkImageView second,
                             VkImageView third )
    {
        m_passes.bind( 0, input );
        m_passes.bind( 1, second );
        m_passes.bind( 2, third );
        m_passes.draw( commands, pipeline, output.view(), output.width(), output.height() );
        if ( m_timer )
        {
            m_timer->mark( commands, std::uint32_t( stage ) );
        }
    }

    void TubeRenderer::prepareMask( VkCommandBuffer commands, const FrameParams& p, std::uint32_t width, std::uint32_t height )
    {
        // The constants fixedMaskMain reads. None of them moves from one frame to the next.
        const float  grain[4]{ p.m_screen.m_phosphor[3] };
        const float* read[7]{ p.m_screen.m_mask,  p.m_screen.m_slotEnds, p.m_screen.m_unit, grain,
                              p.m_optics.m_view,  p.m_optics.m_glass,    p.m_optics.m_picture };
        std::array<float, 28> shape{};
        for ( std::size_t i = 0; i < 7; ++i )
        {
            std::copy_n( read[i], 4, shape.begin() + 4 * i );
        }
        if ( m_fixedMask.image() && m_fixedMask.width() == width && m_fixedMask.height() == height && shape == m_maskShape )
        {
            return;
        }
        m_maskShape = shape;
        ensure( commands, m_fixedMask, width, height );
        m_passes.draw( commands, m_fixedMaskPass, m_fixedMask.view(), width, height );
    }

    void TubeRenderer::render( VkCommandBuffer commands, const TubeTargets& targets, const TubeInput& input, const Tube& tube, const Settings& settings )
    {
        const std::uint32_t width  = targets.m_width;
        const std::uint32_t height = targets.m_height;
        FrameParams         p      = frameParams( input, tube, settings, { targets.m_pictureWidth, targets.m_pictureHeight, m_roomMean }, width, height );
        // The signal-rate passes and bloom have values of their own to work out.
        const Signal        signal      = signalFor( settings.m_standard );
        const bool          encoded     = p.m_video.m_carrier[2] != float( Connection::Rgb );
        const std::uint32_t lineSamples = encoded ? signal.m_samplesPerLine : settings.m_signalWidth;
        const bool          bloomed     = p.m_frame.m_tone[3] > 0;
        m_timer                         = targets.m_timer;
        p.m_video.m_tuning[3]           = targets.m_lettering != VK_NULL_HANDLE ? 1.0f : 0.0f;
        std::copy_n( targets.m_surroundPlace, 4, p.m_frame.m_surround );

        // The format of the scanlines, face, bloom and halation images, and the pipelines to match.
        const int      high  = settings.m_highQuality ? 1 : 0;
        const int      fast  = settings.m_performanceMode ? 1 : 0;
        const VkFormat large = high ? VK_FORMAT_R16G16B16A16_SFLOAT : m_packedFormat;

        m_passes.constants( commands, &p );
        for ( std::uint32_t slot = 0; slot < PassSet::kSlots; ++slot )
        {
            m_passes.bind( slot, VK_NULL_HANDLE );
        }

        // With the room dark there is no reflection, and the blank stays bound.
        if ( settings.m_room > 0 )
        {
            preparePanorama( commands );
        }
        m_passes.bind( 3, m_panorama.view() );
        m_passes.bind( 6, targets.m_lettering );

        VkImageView last    = targets.m_picture;
        VkImageView halo    = VK_NULL_HANDLE;
        VkImageView current = VK_NULL_HANDLE;
        if ( settings.m_enabled )
        {
            ensure( commands, m_signal, settings.m_signalWidth, settings.m_signalHeight );
            ensure( commands, m_lines, width, settings.m_signalHeight, large );
            pass( commands, Stage::Source, m_signalPass, targets.m_pictureLinear, m_signal );
            VkImageView video = m_signal.view();

            if ( encoded )
            {
                ensure( commands, m_wire, lineSamples, settings.m_signalHeight );
                ensure( commands, m_decoded, lineSamples, settings.m_signalHeight );
                // Those two passes read their line length from target.x and sizes.x.
                FrameParams stage = p;
                stage.m_frame.m_target[0] = float( lineSamples );
                m_passes.constants( commands, &stage );
                pass( commands, Stage::Encode, m_encodePass, video, m_wire );
                stage.m_frame.m_sizes[0] = float( lineSamples );
                m_passes.constants( commands, &stage );
                pass( commands, Stage::Decode, m_decodePass, m_wire.view(), m_decoded );
                video = m_decoded.view();
                m_passes.constants( commands, &p );
            }

            // The limiter goes by what the supply last saw.
            const bool supplyFresh = !m_load[0].image();
            ensure( commands, m_load[0], 1, 1 );
            ensure( commands, m_load[1], 1, 1 );
            pass( commands, Stage::Lines, m_linesPass[fast][high], video, m_lines, VK_NULL_HANDLE, m_load[m_loadIndex].view() );
            const VkImageView beam = m_lines.view();
            m_loadIndex ^= 1;
            pass( commands, Stage::Supply, m_supplyPass, beam, m_load[m_loadIndex], m_load[m_loadIndex ^ 1].view() );
            current = m_load[m_loadIndex].view();

            if ( supplyFresh )
            {
                // The first frame draws its lines again, limited by what it has just measured.
                m_passes.bind( 0, video );
                m_passes.bind( 1, VK_NULL_HANDLE );
                m_passes.bind( 2, current );
                m_passes.draw( commands, m_linesPass[fast][high], m_lines.view(), m_lines.width(), m_lines.height() );
            }
            last = beam;

            if ( settings.m_trails || settings.m_faintTail )
            {
                ensure( commands, m_trail[0], m_lines.width(), m_lines.height() );
                ensure( commands, m_trail[1], m_lines.width(), m_lines.height() );
                m_trailIndex ^= 1;
                pass( commands, Stage::Trails, m_trailPass, last, m_trail[m_trailIndex], m_trail[m_trailIndex ^ 1].view() );
                last = m_trail[m_trailIndex].view();
            }

            if ( settings.m_doming )
            {
                // Heat in the mask over a coarse grid; it takes a few seconds to come and go. The cells are
                // near square on the screen, whatever its shape.
                constexpr std::uint32_t kDomeRows    = 24;
                const std::uint32_t     kDomeColumns = std::uint32_t( std::lround( kDomeRows * tube.m_widthMm / tube.m_heightMm ) );
                ensure( commands, m_dome[0], kDomeColumns, kDomeRows );
                ensure( commands, m_dome[1], kDomeColumns, kDomeRows );
                m_domeIndex ^= 1;
                FrameParams stage = p;
                // The first frame starts warmed to what it shows, so that a still picture is settled.
                stage.m_screen.m_wear[0] = m_domeFresh ? 1.0f : float( 1.0 - std::exp( -input.m_seconds / 3.0 ) );
                m_domeFresh     = false;
                m_passes.constants( commands, &stage );
                pass( commands, Stage::Doming, m_domePass, beam, m_dome[m_domeIndex], m_dome[m_domeIndex ^ 1].view(), current );
                m_passes.constants( commands, &p );
            }
            else
            {
                m_domeFresh = true;
            }

            if ( settings.m_burnIn )
            {
                // Worn in steps of a second: each frame's share is too small for the buffer to hold.
                const bool made = !m_burn[0].image() || m_burn[0].width() != std::uint32_t( settings.m_signalWidth ) ||
                                  m_burn[0].height() != std::uint32_t( settings.m_signalHeight );
                ensure( commands, m_burn[0], settings.m_signalWidth, settings.m_signalHeight );
                ensure( commands, m_burn[1], settings.m_signalWidth, settings.m_signalHeight );
                m_burnWaited = made ? 0.0 : m_burnWaited + input.m_seconds;
                if ( m_burnWaited >= 1.0 )
                {
                    m_burnIndex ^= 1;
                    FrameParams stage = p;
                    // Minutes, where a real tube takes months.
                    stage.m_screen.m_wear[1] = float( 1.0 - std::exp( -m_burnWaited / 90.0 ) );
                    m_burnWaited    = 0;
                    m_passes.constants( commands, &stage );
                    pass( commands, Stage::BurnIn, m_burnPass, beam, m_burn[m_burnIndex], m_burn[m_burnIndex ^ 1].view() );
                    m_passes.constants( commands, &p );
                }
            }

            // Halation and the glow around the screen both start from the light of the whole picture.
            const bool surrounded = targets.m_surround != VK_NULL_HANDLE;
            if ( settings.m_halation || surrounded )
            {
                ensure( commands, m_haloEmission, kHaloWidth, kHaloHeight, large );
                pass( commands, Stage::HaloLight, m_haloEmissionPass[high], last, m_haloEmission, VK_NULL_HANDLE, current );
            }

            if ( settings.m_halation )
            {
                prepareGlass( commands, tube );
                ensure( commands, m_halo, kHaloWidth, kHaloHeight, large );
                pass( commands, Stage::HaloSpread, m_haloPass[high], m_haloEmission.view(), m_halo, m_kernel.view() );
                halo = m_halo.view();
            }

            if ( surrounded )
            {
                ensure( commands, m_surroundGrid, kSurroundColumns, kSurroundRows );
                m_passes.bind( 0, m_haloEmission.view() );
                m_passes.draw( commands, m_surroundGridPass, m_surroundGrid.view(), kSurroundColumns, kSurroundRows );
                m_passes.bind( 1, m_surroundGrid.view() );
                m_passes.draw( commands, m_surroundPass, targets.m_surround, targets.m_surroundWidth, targets.m_surroundHeight );
                if ( m_timer )
                {
                    m_timer->mark( commands, std::uint32_t( Stage::Surround ) );
                }
            }

            prepareMask( commands, p, width, height );
            m_passes.bind( 7, m_fixedMask.view() );
        }

        m_passes.bind( 4, settings.m_doming ? m_dome[m_domeIndex].view() : VK_NULL_HANDLE );
        m_passes.bind( 5, settings.m_burnIn ? m_burn[m_burnIndex].view() : VK_NULL_HANDLE );

        if ( bloomed )
        {
            ensure( commands, m_face, width, height, large );
            ensure( commands, m_spread[0], width, height, large );
            ensure( commands, m_spread[1], width, height, large );
            pass( commands, Stage::Face, m_facePass[fast][high], last, m_face, halo, current );
            pass( commands, Stage::BloomAcross, m_bloomAcrossPass[high], m_face.view(), m_spread[0] );
            pass( commands, Stage::BloomDown, m_bloomDownPass[high], m_spread[0].view(), m_spread[1] );
            m_passes.bind( 8, m_face.view() );
            m_passes.bind( 9, m_spread[1].view() );
        }

        m_passes.bind( 0, last );
        m_passes.bind( 1, halo );
        m_passes.bind( 2, current );

        const bool       screenKind = targets.m_format == VK_FORMAT_B8G8R8A8_SRGB;
        const VkPipeline tubePass   = screenKind ? m_tubePass[fast] : m_linearTubePass[fast];
        const VkPipeline offPass    = screenKind ? m_disabledPass : m_linearDisabledPass;

        m_passes.draw( commands, settings.m_enabled ? tubePass : offPass, targets.m_output, width, height );
        if ( m_timer )
        {
            m_timer->mark( commands, std::uint32_t( Stage::Tube ) );
        }
        barrier( commands );
    }

} // namespace crt
