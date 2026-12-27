#include "renderer/tube_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace crt
{

    void TubeRenderer::create( const Gpu& gpu, VkCommandBuffer commands, const ShaderLoader& shader, const HdrImage& room )
    {
        m_gpu = gpu;
        m_passes.create( gpu, commands, sizeof( FrameParams ) );
        const std::pair<const char*, VkPipeline*> passes[]{
            { "signalMain", &m_signalPass },      { "linesMain", &m_linesPass },   { "haloEmissionMain", &m_haloEmissionPass },
            { "haloMain", &m_haloPass },          { "encodeMain", &m_encodePass }, { "decodeMain", &m_decodePass },
            { "supplyMain", &m_supplyPass },      { "trailMain", &m_trailPass },   { "domeMain", &m_domePass },
            { "burnMain", &m_burnPass },          { "faceMain", &m_facePass },     { "bloomAcrossMain", &m_bloomAcrossPass },
            { "bloomDownMain", &m_bloomDownPass } };
        for ( auto [entry, pipeline] : passes )
        {
            *pipeline = m_passes.pipeline( shader, "vsMain", entry, VK_FORMAT_R16G16B16A16_SFLOAT );
        }
        m_tubePass       = m_passes.pipeline( shader, "vsMain", "tubeMain", VK_FORMAT_B8G8R8A8_UNORM );
        m_linearTubePass = m_passes.pipeline( shader, "vsMain", "tubeMain", VK_FORMAT_R32G32B32A32_SFLOAT );

        const std::size_t bytes = room.m_rgba.size() * sizeof( float );
        m_panoramaUpload.create( gpu, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT );
        std::memcpy( m_panoramaUpload.data(), room.m_rgba.data(), bytes );
        m_panorama.create( gpu, commands, std::uint32_t( room.m_width ), std::uint32_t( room.m_height ), VK_FORMAT_R32G32B32A32_SFLOAT );
        m_panorama.copyFrom( commands, m_panoramaUpload.buffer() );
        m_roomMean = room.m_meanLuminance;
    }

    void TubeRenderer::prepareGlass( VkCommandBuffer commands, const Tube& tube )
    {
        const std::array<float, 6> shape{ tube.m_widthMm, tube.m_heightMm, tube.m_thicknessMm, tube.m_index, tube.m_transmission, tube.m_phosphorAlbedo };
        if ( m_kernel.image() && shape == m_kernelShape )
        {
            return;
        }
        m_kernelShape           = shape;
        const auto kernel       = halationKernel( tube, tube.m_widthMm / kHaloWidth, tube.m_heightMm / kHaloHeight, kHaloRadius );
        m_halationTotal         = kernel.m_total;
        m_halationTruncated     = kernel.m_truncated;
        const std::size_t bytes = kernel.m_value.size() * sizeof( float );
        m_kernelUpload.create( m_gpu, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT );
        std::memcpy( m_kernelUpload.data(), kernel.m_value.data(), bytes );
        m_kernel.create( m_gpu, commands, kHaloRadius + 1, kHaloRadius + 1, VK_FORMAT_R32_SFLOAT );
        m_kernel.copyFrom( commands, m_kernelUpload.buffer() );
    }

    void TubeRenderer::ensure( VkCommandBuffer commands, GpuImage& image, std::uint32_t width, std::uint32_t height )
    {
        if ( image.image() && image.width() == width && image.height() == height )
        {
            return;
        }
        // Cleared as it is made: the supply and trail images are read before they are first written.
        image.create( m_gpu, commands, width, height, VK_FORMAT_R16G16B16A16_SFLOAT );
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

    void TubeRenderer::render( VkCommandBuffer commands, const TubeTargets& targets, const TubeInput& input, const Tube& tube, const Settings& settings )
    {
        const std::uint32_t width  = targets.m_width;
        const std::uint32_t height = targets.m_height;
        const FrameParams   p      = frameParams( input, tube, settings, { targets.m_pictureWidth, targets.m_pictureHeight, m_roomMean }, width, height );
        // The signal-rate passes and bloom have values of their own to work out.
        const Signal        signal      = signalFor( settings.m_standard );
        const bool          encoded     = p.m_carrier[2] != float( Connection::Rgb );
        const std::uint32_t lineSamples = encoded ? signal.m_samplesPerLine : settings.m_signalWidth;
        const bool          bloomed     = p.m_tone[3] > 0;
        m_timer                         = targets.m_timer;

        m_passes.constants( commands, &p );
        for ( std::uint32_t slot = 0; slot < PassSet::kSlots; ++slot )
        {
            m_passes.bind( slot, VK_NULL_HANDLE );
        }
        m_passes.bind( 3, m_panorama.view() );
        m_passes.bind( 6, targets.m_lettering );

        VkImageView last    = targets.m_picture;
        VkImageView halo    = VK_NULL_HANDLE;
        VkImageView current = VK_NULL_HANDLE;
        if ( settings.m_enabled )
        {
            ensure( commands, m_signal, settings.m_signalWidth, settings.m_signalHeight );
            ensure( commands, m_lines, width, settings.m_signalHeight );
            pass( commands, Stage::Source, m_signalPass, targets.m_picture, m_signal );
            VkImageView video = m_signal.view();
            if ( encoded )
            {
                ensure( commands, m_wire, lineSamples, settings.m_signalHeight );
                ensure( commands, m_decoded, lineSamples, settings.m_signalHeight );
                // Those two passes read their line length from target.x and sizes.x.
                FrameParams stage = p;
                stage.m_target[0] = float( lineSamples );
                m_passes.constants( commands, &stage );
                pass( commands, Stage::Encode, m_encodePass, video, m_wire );
                stage.m_sizes[0] = float( lineSamples );
                m_passes.constants( commands, &stage );
                pass( commands, Stage::Decode, m_decodePass, m_wire.view(), m_decoded );
                video = m_decoded.view();
                m_passes.constants( commands, &p );
            }
            pass( commands, Stage::Lines, m_linesPass, video, m_lines );
            last = m_lines.view();

            if ( settings.m_trails || settings.m_faintTail )
            {
                ensure( commands, m_trail[0], m_lines.width(), m_lines.height() );
                ensure( commands, m_trail[1], m_lines.width(), m_lines.height() );
                m_trailIndex ^= 1;
                pass( commands, Stage::Trails, m_trailPass, last, m_trail[m_trailIndex], m_trail[m_trailIndex ^ 1].view() );
                last = m_trail[m_trailIndex].view();
            }
            ensure( commands, m_load[0], 1, 1 );
            ensure( commands, m_load[1], 1, 1 );
            m_loadIndex ^= 1;
            pass( commands, Stage::Supply, m_supplyPass, last, m_load[m_loadIndex], m_load[m_loadIndex ^ 1].view() );
            current = m_load[m_loadIndex].view();
            if ( settings.m_doming )
            {
                // Heat in the mask over a coarse grid; it takes a few seconds to come and go.
                ensure( commands, m_dome[0], 32, 24 );
                ensure( commands, m_dome[1], 32, 24 );
                m_domeIndex ^= 1;
                FrameParams stage = p;
                // The first frame starts warmed to what it shows, so that a still picture is settled.
                stage.m_wear[0] = m_domeFresh ? 1.0f : float( 1.0 - std::exp( -input.m_seconds / 3.0 ) );
                m_domeFresh     = false;
                m_passes.constants( commands, &stage );
                pass( commands, Stage::Doming, m_domePass, last, m_dome[m_domeIndex], m_dome[m_domeIndex ^ 1].view(), current );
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
                    stage.m_wear[1] = float( 1.0 - std::exp( -m_burnWaited / 90.0 ) );
                    m_burnWaited    = 0;
                    m_passes.constants( commands, &stage );
                    pass( commands, Stage::BurnIn, m_burnPass, last, m_burn[m_burnIndex], m_burn[m_burnIndex ^ 1].view() );
                    m_passes.constants( commands, &p );
                }
            }
            if ( settings.m_halation )
            {
                prepareGlass( commands, tube );
                ensure( commands, m_haloEmission, kHaloWidth, kHaloHeight );
                ensure( commands, m_halo, kHaloWidth, kHaloHeight );
                pass( commands, Stage::HaloLight, m_haloEmissionPass, last, m_haloEmission, VK_NULL_HANDLE, current );
                pass( commands, Stage::HaloSpread, m_haloPass, m_haloEmission.view(), m_halo, m_kernel.view() );
                halo = m_halo.view();
            }
        }
        m_passes.bind( 4, settings.m_doming ? m_dome[m_domeIndex].view() : VK_NULL_HANDLE );
        m_passes.bind( 5, settings.m_burnIn ? m_burn[m_burnIndex].view() : VK_NULL_HANDLE );
        if ( bloomed )
        {
            ensure( commands, m_face, width, height );
            ensure( commands, m_spread[0], width, height );
            ensure( commands, m_spread[1], width, height );
            pass( commands, Stage::Face, m_facePass, last, m_face, halo, current );
            pass( commands, Stage::BloomAcross, m_bloomAcrossPass, m_face.view(), m_spread[0] );
            pass( commands, Stage::BloomDown, m_bloomDownPass, m_spread[0].view(), m_spread[1] );
            m_passes.bind( 8, m_face.view() );
            m_passes.bind( 9, m_spread[1].view() );
        }
        m_passes.bind( 0, last );
        m_passes.bind( 1, halo );
        m_passes.bind( 2, current );
        m_passes.draw( commands, targets.m_format == VK_FORMAT_B8G8R8A8_UNORM ? m_tubePass : m_linearTubePass, targets.m_output, width, height );
        if ( m_timer )
        {
            m_timer->mark( commands, std::uint32_t( Stage::Tube ) );
        }
        barrier( commands );
    }

} // namespace crt
