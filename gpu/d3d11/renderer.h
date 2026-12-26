#pragma once
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <dcomp.h>
#include <winrt/base.h>

#include <cstdint>
#include <string>
#include <vector>

#include "core/hdr_image.h"
#include "core/pixel_grid.h"
#include <array>

#include "core/tube.h"

namespace crt
{

// What to draw, in the window's terms. The renderer adds the tube's parameters.
struct View
{
    float cropOrigin[2]{}; // region of the source behind the output, in source pixels
    float cropSize[2]{};
    float kept[2]{1, 1}; // share of that region, about its centre, that is source; the rest is black
    float enlarged = 1;  // source pixels to one of the original picture, where it was found enlarged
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
    bool linear = false;         // a reference render: drawImage() gives linear light as four floats a pixel
    float toneWhite = -1;        // tone map, with the light that comes out as full white; 0: no such
                                 // light (plain Reinhard); below 0: no tone map
    bool magnify = false;        // the magnifying glass is out, so its button is lit
    float lens[3]{};             // where it is: centre and radius (0: not on the picture)
    bool readout = false;        // the benchmark figures are up, so the bug is lit
    float label[4]{};            // where the hovered button's name goes: left, top, width, height
    float snow = 0;              // how much of the picture is tuner static, which only the aerial input has
    float muted = 0;             // how far the set blanks the picture while it changes over
    bool shadow = false;         // lets the black around the picture clear with distance
    float frameOpacity = 1;      // of that frame
    float buttons = 0;           // opacity of the buttons at the top right
    double seconds = 1.0;        // since the previous draw, for the supply and trails
    double time = 0;             // running clock, for hum and degauss
    crt::PowerState power;
    long long field = 0; // counts signal fields, for the moving parts of the signal
};

// A game has a number of lines of its own, whether or not it has been enlarged. Like the console,
// give each a scanline and leave the rest black, where they are about as many as the set's:
// rescaling would mix rows. Gives the source pixels to a row when so, and 0 when the source is
// scaled to fill the lines.
inline float sourceRowsPerLine(const View& view, const crt::Settings& settings)
{
    const float rows = view.cropSize[1] * view.kept[1] / view.enlarged;
    const bool fits = view.kept[1] == 1 && settings.standard != crt::Standard::Native && !settings.interlacing() && rows <= settings.signalHeight &&
                      rows >= settings.signalHeight * 2 / 3;
    return fits ? view.enlarged : 0.0f;
}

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
        return float(sourceDesc_.Width);
    }
    float sourceHeight() const
    {
        return float(sourceDesc_.Height);
    }
    double halationTotal() const
    {
        return halationTotal_;
    }
    double halationTruncated() const
    {
        return halationTruncated_;
    }

  private:
    struct Buffer
    {
        winrt::com_ptr<ID3D11Texture2D> texture;
        winrt::com_ptr<ID3D11ShaderResourceView> view;
        winrt::com_ptr<ID3D11RenderTargetView> target;
        UINT width = 0, height = 0;
    };

    void ensure(Buffer& buffer, UINT width, UINT height);
    void pass(ID3D11PixelShader* shader, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output, UINT width, UINT height,
              ID3D11ShaderResourceView* second = nullptr, ID3D11ShaderResourceView* third = nullptr);
    void prepareGlass(const crt::Tube& tube);
    void render(ID3D11RenderTargetView* output, UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings);

    winrt::com_ptr<ID3D11Device> device_;
    winrt::com_ptr<ID3D11DeviceContext> context_;
    winrt::com_ptr<IDXGISwapChain1> swapChain_;
    HANDLE frameSlot_ = nullptr; // signalled when a frame may be queued
    winrt::com_ptr<IDCompositionDevice> composition_;
    winrt::com_ptr<IDCompositionTarget> target_;
    winrt::com_ptr<IDCompositionVisual> visual_;
    winrt::com_ptr<ID3D11RenderTargetView> renderTarget_;
    winrt::com_ptr<ID3D11VertexShader> vertexShader_;
    winrt::com_ptr<ID3D11PixelShader> signalShader_, linesShader_, tubeShader_;
    winrt::com_ptr<ID3D11Buffer> constants_;
    winrt::com_ptr<ID3D11Texture2D> source_;
    winrt::com_ptr<ID3D11ShaderResourceView> sourceView_;
    winrt::com_ptr<ID3D11ShaderResourceView> cardView_;
    winrt::com_ptr<ID3D11ShaderResourceView> captionView_;
    winrt::com_ptr<ID3D11ShaderResourceView> labelView_;
    std::wstring labelName_;
    UINT cardWidth_ = 0, cardHeight_ = 0;
    D3D11_TEXTURE2D_DESC sourceDesc_{};
    Buffer signal_, wire_, decoded_, lines_, haloEmission_, halo_;
    winrt::com_ptr<ID3D11PixelShader> encodeShader_, decodeShader_, supplyShader_, trailShader_;
    Buffer load_[2], trail_[2], dome_[2], burn_[2];
    Buffer face_, spread_[2]; // for bloom
    winrt::com_ptr<ID3D11PixelShader> faceShader_, bloomAcrossShader_, bloomDownShader_;
    winrt::com_ptr<ID3D11PixelShader> domeShader_, burnShader_;
    int domeIndex_ = 0, burnIndex_ = 0;
    bool domeFresh_ = true;
    double burnWaited_ = 0; // seconds of light not yet counted
    int loadIndex_ = 0, trailIndex_ = 0;
    winrt::com_ptr<ID3D11PixelShader> haloEmissionShader_, haloShader_;
    winrt::com_ptr<ID3D11SamplerState> sampler_;
    winrt::com_ptr<ID3D11ShaderResourceView> kernelView_;
    std::array<float, 6> kernelShape_{}; // what the kernel was worked out for
    winrt::com_ptr<ID3D11ShaderResourceView> panorama_;
    float roomMean_ = 1;
    double halationTotal_ = 0, halationTruncated_ = 0;
    UINT width_ = 0, height_ = 0;
};

} // namespace crt
