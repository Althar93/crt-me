#ifndef CRTME_PLATFORM_WINDOWS_SCREEN_RENDERER_H
#define CRTME_PLATFORM_WINDOWS_SCREEN_RENDERER_H
//! The program's renderer: the captured screen (or a picture of our own) through the tube, the
//! program's marks over it, and on to the window or into memory.
#include <windows.h>
#include <d3d11.h>
#include <winrt/base.h>

#include <cstdint>
#include <string>
#include <vector>

#include "app/ui_pass.h"
#include "app/view.h"
#include "core/pixel_grid.h"
#include "platform/windows/bridge.h"
#include "platform/windows/presenter.h"
#include "renderer/vulkan_device.h"
#include "platform/windows/about.h"
#include "renderer/tube_renderer.h"

namespace crt
{

    //! The glow around the screen is drawn at this fraction of the monitor's size, each way.
    inline constexpr UINT kSurroundShrink = 8;

    //! The glow around the screen as drawImage hands it back: an image standing for the whole monitor,
    //! with the picture's place on it as FrameLayoutParams::m_surround has it.
    struct SurroundShot
    {
        UINT                      m_width  = 0;
        UINT                      m_height = 0;
        float                     m_place[4]{};
        std::vector<std::uint8_t> m_bgra;
    };

    class Renderer
    {
      public:
        void initDevice();
        void attachWindow( HWND hwnd );
        void resize( UINT width, UINT height );
        //! The window that blacks out the screen around the picture, for the glow to be drawn on.
        void attachSurround( HWND hwnd )
        {
            m_surroundWindow = hwnd;
        }
        //! Whether the following frames light that window, and where the output is on the screen.
        void setSurround( bool lit, const RECT& picture = {} );
        //! Keeps a copy of the newest source frame, so the window can move over a still screen.
        void setSource( ID3D11Texture2D* frame );
        void setSourcePixels( const std::vector<std::uint8_t>& bgra, UINT width, UINT height );
        //! Draws to the window.
        //! Whether the screen can take another frame. A true result must be followed by draw().
        bool readyForFrame();
        //! For the benchmark: which present was made last, and when one reached the screen.
        UINT   lastPresentId();
        bool   shownFrame( UINT& presentId, long long& qpc );
        double videoMemoryBytes();
        //! Looks for enlarged pixels in a region of the latest source picture.
        crt::PixelGrid pixelGrid( RECT region );
        //! A picture of our own that View::m_card shows in place of the captured screen.
        void setCard( const std::vector<std::uint8_t>& bgra, UINT width, UINT height );
        //! The name shown where View::m_label says, clear of the tube's own picture.
        void                setLabel( const std::wstring& name, const std::vector<std::uint8_t>& bgra, UINT width, UINT height );
        const std::wstring& labelName() const
        {
            return m_labelName;
        }
        //! The benchmark's panel, shown where View::m_chart says; no pixels takes it away.
        void setChart( const std::vector<std::uint8_t>& bgra, UINT width, UINT height );
        UINT chartWidth() const
        {
            return m_chart.width();
        }
        UINT chartHeight() const
        {
            return m_chart.height();
        }
        //! The processor's time in the last draw(), from CpuStage::Wait on; the rest are zero.
        const CpuTimes& drawTimes() const
        {
            return m_drawTimes;
        }
        //! Each stage's cost in the frames drawn with View::m_readout since this was last asked.
        crt::StageTimes takeStageTimes();
        //! The same for one frame drawn off screen over and over, as drawImage does.
        crt::StageTimes timeStages( UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings );
        //! Lettering that View::m_caption lays over the picture, clear where its alpha is zero.
        void setCaption( const std::vector<std::uint8_t>& bgra, UINT width, UINT height );
        void draw( const View& view, const crt::Tube& tube, const crt::Settings& settings );
        //! Draws off screen and returns BGRA pixels. gpuMs receives the mean GPU time of a frame.
        std::vector<std::uint8_t> drawImage( UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings, double& gpuMs,
                                             bool once = false, SurroundShot* surround = nullptr );
        //! Fraction of pure magenta pixels in a region of the source copy. Used by the self-test.
        double magentaFraction( RECT region );

        ID3D11Device* device() const
        {
            return m_device.get();
        }
        float sourceWidth() const
        {
            return float( m_source.width() );
        }
        float sourceHeight() const
        {
            return float( m_source.height() );
        }
        double halationTotal() const
        {
            return m_tube.halationTotal();
        }
        double halationTruncated() const
        {
            return m_tube.halationTruncated();
        }

      private:
        //! Keeps the finished-frame image the size of the window.
        void sizeOutput();
        //! Records the tube and the program's marks into an image of the given kind.
        void render( VkCommandBuffer commands, VkImageView output, VkFormat format, std::uint32_t width, std::uint32_t height, const View& view,
                     const crt::Tube& tube, const crt::Settings& settings, GpuTimer* timer = nullptr, const TubeTargets* surround = nullptr );
        //! Adds up the frame the timer last timed, which must have run.
        void collectTimes();
        //! Puts our own pixels into an image only Vulkan sees.
        void upload( GpuImage& image, const std::vector<std::uint8_t>& bgra, UINT width, UINT height );

        //! The Vulkan device outlasts everything made from it, so it comes first.
        struct OwnedGpu
        {
            VulkanDevice m_gpu;
            ~OwnedGpu()
            {
                destroyVulkanDevice( m_gpu );
            }
        } m_vulkan;

        winrt::com_ptr<ID3D11Device>        m_device;
        winrt::com_ptr<ID3D11DeviceContext> m_context;
        Presenter                           m_presenter;
        SharedFence                         m_fence;
        SharedTexture                       m_source;
        SharedTexture                       m_output; //!< the captured frame, and the finished one
        HWND                                m_surroundWindow = nullptr;
        Presenter                           m_surroundPresenter;
        SharedTexture                       m_surroundOutput;
        float                               m_surroundPlace[4]{};
        bool                                m_surroundLit = false;
        GpuImage                            m_card;
        GpuImage                            m_caption;
        GpuImage                            m_label;
        GpuImage                            m_chart;
        CpuTimes                            m_drawTimes{};
        GpuTimer                            m_timer;
        crt::StageTimes                     m_times; //!< added up, not yet divided
        TubeRenderer                        m_tube;
        UiPass                              m_ui;
        Commands                            m_commands; //!< last, so that it waits for the GPU before anything goes
        std::wstring                        m_labelName;
    };

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_SCREEN_RENDERER_H
