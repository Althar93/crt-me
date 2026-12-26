#pragma once
// The tube on the GPU: a picture that is already a texture goes in, and the set showing it is
// drawn into a target. Nothing here knows of windows, capture or files.
#include <d3d11.h>
#include <winrt/base.h>

#include <array>
#include <functional>
#include <vector>

#include "core/frame_params.h"
#include "core/hdr_image.h"

namespace crt
{

// Gives the compiled code of a shader, by the name of its entry point.
using ShaderLoader = std::function<std::vector<char>(const char* entry)>;

// Where one frame comes from and goes to.
struct TubeTargets
{
    ID3D11ShaderResourceView* picture = nullptr; // the source
    float pictureWidth = 0, pictureHeight = 0;
    ID3D11ShaderResourceView* lettering = nullptr; // the set's on-screen display, laid over the signal; may be null
    ID3D11RenderTargetView* output = nullptr;
    UINT width = 0, height = 0; // of the output
};

// One screen: it keeps what lasts from frame to frame (trails, supply, heat, burn-in).
class TubeRenderer
{
  public:
    void create(ID3D11Device* device, const ShaderLoader& shader, const HdrImage& room);
    void render(const TubeTargets& targets, const TubeInput& input, const Tube& tube, const Settings& settings);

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
    void prepareGlass(const Tube& tube);

    winrt::com_ptr<ID3D11Device> device_;
    winrt::com_ptr<ID3D11DeviceContext> context_;
    winrt::com_ptr<ID3D11VertexShader> vertexShader_;
    winrt::com_ptr<ID3D11PixelShader> signalShader_, linesShader_, tubeShader_;
    winrt::com_ptr<ID3D11Buffer> constants_;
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
};

} // namespace crt
