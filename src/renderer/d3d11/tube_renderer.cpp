#include "renderer/d3d11/tube_renderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

using winrt::check_hresult;

namespace crt
{

void TubeRenderer::create(ID3D11Device* device, const ShaderLoader& shader, const HdrImage& room)
{
    device_.copy_from(device);
    device_->GetImmediateContext(context_.put());

    auto vs = shader("vsMain");
    check_hresult(device_->CreateVertexShader(vs.data(), vs.size(), nullptr, vertexShader_.put()));
    const std::pair<const char*, ID3D11PixelShader**> pixelShaders[]{{"signalMain", signalShader_.put()},
                                                                     {"linesMain", linesShader_.put()},
                                                                     {"tubeMain", tubeShader_.put()},
                                                                     {"haloEmissionMain", haloEmissionShader_.put()},
                                                                     {"haloMain", haloShader_.put()},
                                                                     {"encodeMain", encodeShader_.put()},
                                                                     {"decodeMain", decodeShader_.put()},
                                                                     {"supplyMain", supplyShader_.put()},
                                                                     {"trailMain", trailShader_.put()},
                                                                     {"domeMain", domeShader_.put()},
                                                                     {"burnMain", burnShader_.put()},
                                                                     {"faceMain", faceShader_.put()},
                                                                     {"bloomAcrossMain", bloomAcrossShader_.put()},
                                                                     {"bloomDownMain", bloomDownShader_.put()}};
    for (auto [name, made] : pixelShaders)
    {
        auto code = shader(name);
        check_hresult(device_->CreatePixelShader(code.data(), code.size(), nullptr, made));
    }

    D3D11_BUFFER_DESC buffer{sizeof(FrameParams), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    check_hresult(device_->CreateBuffer(&buffer, nullptr, constants_.put()));

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    check_hresult(device_->CreateSamplerState(&sampler, sampler_.put()));

    D3D11_TEXTURE2D_DESC desc{UINT(room.width),      UINT(room.height),          1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, {1, 0},
                              D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{room.rgba.data(), UINT(room.width) * 16, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    check_hresult(device_->CreateShaderResourceView(texture.get(), nullptr, panorama_.put()));
    roomMean_ = room.meanLuminance;
}

void TubeRenderer::prepareGlass(const Tube& tube)
{
    const std::array<float, 6> shape{tube.widthMm, tube.heightMm, tube.thicknessMm, tube.index, tube.transmission, tube.phosphorAlbedo};
    if (kernelView_ && shape == kernelShape_)
    {
        return;
    }
    kernelShape_ = shape;
    kernelView_ = nullptr;
    const auto kernel = halationKernel(tube, tube.widthMm / kHaloWidth, tube.heightMm / kHaloHeight, kHaloRadius);
    halationTotal_ = kernel.total;
    halationTruncated_ = kernel.truncated;
    D3D11_TEXTURE2D_DESC desc{kHaloRadius + 1, kHaloRadius + 1, 1, 1, DXGI_FORMAT_R32_FLOAT, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{kernel.value.data(), (kHaloRadius + 1) * sizeof(float), 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    check_hresult(device_->CreateShaderResourceView(texture.get(), nullptr, kernelView_.put()));
}

void TubeRenderer::ensure(Buffer& buffer, UINT width, UINT height)
{
    if (buffer.texture && buffer.width == width && buffer.height == height)
    {
        return;
    }
    buffer = {};
    D3D11_TEXTURE2D_DESC desc{
        width, height, 1, 1, DXGI_FORMAT_R16G16B16A16_FLOAT, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, 0};
    check_hresult(device_->CreateTexture2D(&desc, nullptr, buffer.texture.put()));
    check_hresult(device_->CreateShaderResourceView(buffer.texture.get(), nullptr, buffer.view.put()));
    check_hresult(device_->CreateRenderTargetView(buffer.texture.get(), nullptr, buffer.target.put()));
    // The supply and trail buffers are read before they are first written.
    const float black[4]{};
    context_->ClearRenderTargetView(buffer.target.get(), black);
    buffer.width = width;
    buffer.height = height;
}

void TubeRenderer::pass(ID3D11PixelShader* shader, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output, UINT width, UINT height,
                        ID3D11ShaderResourceView* second, ID3D11ShaderResourceView* third)
{
    D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context_->OMSetRenderTargets(1, &output, nullptr);
    context_->RSSetViewports(1, &viewport);
    context_->PSSetShader(shader, nullptr, 0);
    ID3D11ShaderResourceView* inputs[]{input, second, third};
    context_->PSSetShaderResources(0, 3, inputs);
    context_->Draw(3, 0);
    // Unbind, so this texture can be the next pass's output or input.
    ID3D11ShaderResourceView* none[]{nullptr, nullptr, nullptr};
    context_->PSSetShaderResources(0, 3, none);
    context_->OMSetRenderTargets(0, nullptr, nullptr);
}

void TubeRenderer::render(const TubeTargets& targets, const TubeInput& input, const Tube& tube, const Settings& settings)
{
    const UINT width = targets.width, height = targets.height;
    const FrameParams p = frameParams(input, tube, settings, {targets.pictureWidth, targets.pictureHeight, roomMean_}, width, height);
    // The signal-rate passes and bloom have values of their own to work out.
    const Signal signal = signalFor(settings.standard);
    const bool encoded = p.carrier[2] != float(Connection::Rgb);
    const UINT lineSamples = encoded ? signal.samplesPerLine : settings.signalWidth;
    const bool bloomed = p.tone[3] > 0;

    context_->UpdateSubresource(constants_.get(), 0, nullptr, &p, 0, 0);

    // The device may be shared with whoever draws around this.
    context_->IASetInputLayout(nullptr);
    context_->GSSetShader(nullptr, nullptr, 0);
    context_->RSSetState(nullptr);
    context_->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context_->OMSetDepthStencilState(nullptr, 0);

    ID3D11Buffer* buffers[]{constants_.get()};
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vertexShader_.get(), nullptr, 0);
    context_->PSSetConstantBuffers(0, 1, buffers);
    ID3D11SamplerState* samplers[]{sampler_.get()};
    context_->PSSetSamplers(0, 1, samplers);

    ID3D11ShaderResourceView* lettering[]{targets.lettering};
    context_->PSSetShaderResources(6, 1, lettering);
    ID3D11ShaderResourceView* last = targets.picture;
    ID3D11ShaderResourceView* halo = nullptr;
    ID3D11ShaderResourceView* current = nullptr;
    if (settings.enabled)
    {
        ensure(signal_, settings.signalWidth, settings.signalHeight);
        ensure(lines_, width, settings.signalHeight);
        pass(signalShader_.get(), targets.picture, signal_.target.get(), signal_.width, signal_.height);
        ID3D11ShaderResourceView* video = signal_.view.get();
        if (encoded)
        {
            ensure(wire_, lineSamples, settings.signalHeight);
            ensure(decoded_, lineSamples, settings.signalHeight);
            // Those two passes read their line length from target.x and sizes.x.
            FrameParams stage = p;
            stage.target[0] = float(lineSamples);
            context_->UpdateSubresource(constants_.get(), 0, nullptr, &stage, 0, 0);
            pass(encodeShader_.get(), video, wire_.target.get(), wire_.width, wire_.height);
            stage.sizes[0] = float(lineSamples);
            context_->UpdateSubresource(constants_.get(), 0, nullptr, &stage, 0, 0);
            pass(decodeShader_.get(), wire_.view.get(), decoded_.target.get(), decoded_.width, decoded_.height);
            video = decoded_.view.get();
            context_->UpdateSubresource(constants_.get(), 0, nullptr, &p, 0, 0);
        }
        pass(linesShader_.get(), video, lines_.target.get(), lines_.width, lines_.height);
        last = lines_.view.get();

        if (settings.trails || settings.faintTail)
        {
            ensure(trail_[0], lines_.width, lines_.height);
            ensure(trail_[1], lines_.width, lines_.height);
            trailIndex_ ^= 1;
            pass(trailShader_.get(), last, trail_[trailIndex_].target.get(), lines_.width, lines_.height, trail_[trailIndex_ ^ 1].view.get());
            last = trail_[trailIndex_].view.get();
        }
        ensure(load_[0], 1, 1);
        ensure(load_[1], 1, 1);
        loadIndex_ ^= 1;
        pass(supplyShader_.get(), last, load_[loadIndex_].target.get(), 1, 1, load_[loadIndex_ ^ 1].view.get());
        current = load_[loadIndex_].view.get();
        if (settings.doming)
        {
            // Heat in the mask over a coarse grid; it takes a few seconds to come and go.
            ensure(dome_[0], 32, 24);
            ensure(dome_[1], 32, 24);
            domeIndex_ ^= 1;
            FrameParams stage = p;
            // The first frame starts warmed to what it shows, so that a still picture is settled.
            stage.wear[0] = domeFresh_ ? 1.0f : float(1.0 - std::exp(-input.seconds / 3.0));
            domeFresh_ = false;
            context_->UpdateSubresource(constants_.get(), 0, nullptr, &stage, 0, 0);
            pass(domeShader_.get(), last, dome_[domeIndex_].target.get(), 32, 24, dome_[domeIndex_ ^ 1].view.get(), current);
            context_->UpdateSubresource(constants_.get(), 0, nullptr, &p, 0, 0);
        }
        else
        {
            domeFresh_ = true;
        }
        if (settings.burnIn)
        {
            // Worn in steps of a second: each frame's share is too small for the buffer to hold.
            const bool made = !burn_[0].texture || burn_[0].width != UINT(settings.signalWidth) || burn_[0].height != UINT(settings.signalHeight);
            ensure(burn_[0], settings.signalWidth, settings.signalHeight);
            ensure(burn_[1], settings.signalWidth, settings.signalHeight);
            burnWaited_ = made ? 0.0 : burnWaited_ + input.seconds;
            if (burnWaited_ >= 1.0)
            {
                burnIndex_ ^= 1;
                FrameParams stage = p;
                // Minutes, where a real tube takes months.
                stage.wear[1] = float(1.0 - std::exp(-burnWaited_ / 90.0));
                burnWaited_ = 0;
                context_->UpdateSubresource(constants_.get(), 0, nullptr, &stage, 0, 0);
                pass(burnShader_.get(), last, burn_[burnIndex_].target.get(), burn_[0].width, burn_[0].height, burn_[burnIndex_ ^ 1].view.get());
                context_->UpdateSubresource(constants_.get(), 0, nullptr, &p, 0, 0);
            }
        }
        if (settings.halation)
        {
            prepareGlass(tube);
            ensure(haloEmission_, kHaloWidth, kHaloHeight);
            ensure(halo_, kHaloWidth, kHaloHeight);
            pass(haloEmissionShader_.get(), last, haloEmission_.target.get(), kHaloWidth, kHaloHeight, nullptr, current);
            pass(haloShader_.get(), haloEmission_.view.get(), halo_.target.get(), kHaloWidth, kHaloHeight, kernelView_.get());
            halo = halo_.view.get();
        }
    }
    ID3D11ShaderResourceView* room[]{panorama_.get()};
    context_->PSSetShaderResources(3, 1, room);
    ID3D11ShaderResourceView* wear[]{settings.doming ? dome_[domeIndex_].view.get() : nullptr, settings.burnIn ? burn_[burnIndex_].view.get() : nullptr};
    context_->PSSetShaderResources(4, 2, wear);
    ID3D11ShaderResourceView* glow[]{nullptr, nullptr};
    if (bloomed)
    {
        ensure(face_, width, height);
        ensure(spread_[0], width, height);
        ensure(spread_[1], width, height);
        pass(faceShader_.get(), last, face_.target.get(), width, height, halo, current);
        pass(bloomAcrossShader_.get(), face_.view.get(), spread_[0].target.get(), width, height);
        pass(bloomDownShader_.get(), spread_[0].view.get(), spread_[1].target.get(), width, height);
        glow[0] = face_.view.get();
        glow[1] = spread_[1].view.get();
    }
    context_->PSSetShaderResources(8, 2, glow);
    pass(tubeShader_.get(), last, targets.output, width, height, halo, current);
    ID3D11ShaderResourceView* none[]{nullptr, nullptr};
    context_->PSSetShaderResources(4, 2, none); // the next frame draws into them
    context_->PSSetShaderResources(8, 2, none);
}

} // namespace crt
