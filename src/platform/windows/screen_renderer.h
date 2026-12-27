#pragma once
// The program's renderer: the captured screen (or a picture of our own) through the tube, the
// program's marks over it, and on to the window or into memory.
#include <windows.h>
#include <d3d11.h>
#include <winrt/base.h>

#include <cstdint>
#include <string>
#include <vector>

#include "core/pixel_grid.h"
#include "platform/windows/bridge.h"
#include "platform/windows/presenter.h"
#include "platform/windows/ui_pass.h"
#include "renderer/device.h"
#include "platform/windows/about.h"
#include "renderer/tube_renderer.h"

namespace crt
{

// What to draw, in the window's terms: the tube's input, and what the program puts around it.
struct View : TubeInput
{
    float borderWidth = 0;
    bool testPattern = false; // solid magenta, for the self-test
    float outline = 0;        // opacity of the move and resize outline
    int activeZone = 0;
    float uiScale = 1;
    bool separateFrames = false; // draws the yellow output frame
    bool card = false;           // shows the card instead of the captured screen
    bool caption = false;        // lays the caption over it
    bool widthGiven = false;     // the signal is as wide as the settings say, whatever the source
    int trueSize = 1;            // its button: 0 not to be had (grey), 1 off, 2 on
    bool full = false;           // fills the screen, so its button offers the way back
    bool magnify = false;        // the magnifying glass is out, so its button is lit
    bool readout = false;        // the benchmark figures are up, so the bug is lit
    float label[4]{};            // where the hovered button's name goes: left, top, width, height
    float chart[4]{};            // where the benchmark's panel goes, the same way
    float frameOpacity = 1;      // of that frame
    float buttons = 0;           // opacity of the buttons at the top right
};

class Renderer
{
  public:
    void initDevice();
    void attachWindow(HWND hwnd);
    void resize(UINT width, UINT height);
    // Keeps a copy of the newest source frame, so the window can move over a still screen.
    void setSource(ID3D11Texture2D* frame);
    void setSourcePixels(const std::vector<std::uint8_t>& bgra, UINT width, UINT height);
    // Draws to the window.
    // Whether the screen can take another frame. A true result must be followed by draw().
    bool readyForFrame();
    // For the benchmark: which present was made last, and when one reached the screen.
    UINT lastPresentId();
    bool shownFrame(UINT& presentId, long long& qpc);
    double videoMemoryBytes();
    // Looks for enlarged pixels in a region of the latest source picture.
    crt::PixelGrid pixelGrid(RECT region);
    // A picture of our own that View::card shows in place of the captured screen.
    void setCard(const std::vector<std::uint8_t>& bgra, UINT width, UINT height);
    // The name shown where View::label says, clear of the tube's own picture.
    void setLabel(const std::wstring& name, const std::vector<std::uint8_t>& bgra, UINT width, UINT height);
    const std::wstring& labelName() const
    {
        return labelName_;
    }
    // The benchmark's panel, shown where View::chart says; no pixels takes it away.
    void setChart(const std::vector<std::uint8_t>& bgra, UINT width, UINT height);
    UINT chartWidth() const
    {
        return chart_.width();
    }
    UINT chartHeight() const
    {
        return chart_.height();
    }
    // The processor's time in the last draw(), from CpuStage::Wait on; the rest are zero.
    const CpuTimes& drawTimes() const
    {
        return drawTimes_;
    }
    // Each stage's cost in the frames drawn with View::readout since this was last asked.
    crt::StageTimes takeStageTimes();
    // The same for one frame drawn off screen over and over, as drawImage does.
    crt::StageTimes timeStages(UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings);
    // Lettering that View::caption lays over the picture, clear where its alpha is zero.
    void setCaption(const std::vector<std::uint8_t>& bgra, UINT width, UINT height);
    void draw(const View& view, const crt::Tube& tube, const crt::Settings& settings);
    // Draws off screen and returns BGRA pixels. gpuMs receives the mean GPU time of a frame.
    std::vector<std::uint8_t> drawImage(UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings, double& gpuMs,
                                        bool once = false);
    // Fraction of pure magenta pixels in a region of the source copy. Used by the self-test.
    double magentaFraction(RECT region);

    ID3D11Device* device() const
    {
        return device_.get();
    }
    float sourceWidth() const
    {
        return float(source_.width());
    }
    float sourceHeight() const
    {
        return float(source_.height());
    }
    double halationTotal() const
    {
        return tube_.halationTotal();
    }
    double halationTruncated() const
    {
        return tube_.halationTruncated();
    }

  private:
    // Keeps the finished-frame image the size of the window.
    void sizeOutput();
    // Records the tube and the program's marks into an image of the given kind.
    void render(VkCommandBuffer commands, VkImageView output, VkFormat format, std::uint32_t width, std::uint32_t height, const View& view,
                const crt::Tube& tube, const crt::Settings& settings, GpuTimer* timer = nullptr);
    // Adds up the frame the timer last timed, which must have run.
    void collectTimes();
    // Puts our own pixels into an image only Vulkan sees.
    void upload(GpuImage& image, const std::vector<std::uint8_t>& bgra, UINT width, UINT height);

    // The Vulkan device outlasts everything made from it, so it comes first.
    struct OwnedGpu
    {
        Gpu gpu;
        ~OwnedGpu()
        {
            destroyGpu(gpu);
        }
    } vulkan_;

    winrt::com_ptr<ID3D11Device> device_;
    winrt::com_ptr<ID3D11DeviceContext> context_;
    Presenter presenter_;
    SharedFence fence_;
    SharedTexture source_, output_; // the captured frame, and the finished one
    GpuImage card_, caption_, label_, chart_;
    CpuTimes drawTimes_{};
    GpuTimer timer_;
    crt::StageTimes times_; // added up, not yet divided
    TubeRenderer tube_;
    UiPass ui_;
    Commands commands_; // last, so that it waits for the GPU before anything goes
    std::wstring labelName_;
};

} // namespace crt
