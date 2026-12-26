#include "gpu/d3d11/renderer.h"

#include "platform/windows/shadow.h"
#include "core/chroma.h"
#include "core/glass.h"
#include "core/signal.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

using winrt::check_hresult;

namespace crt
{

namespace
{

std::vector<char> loadShader(const wchar_t* name)
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    auto path = std::filesystem::path(exe).parent_path() / L"shaders" / name;
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), L"Missing compiled shader");
    }
    return {std::istreambuf_iterator<char>(file), {}};
}

// The panorama beside the program.
crt::HdrImage loadRoom()
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::ifstream file(std::filesystem::path(exe).parent_path() / L"room" / L"lythwood_room_1k.hdr", std::ios::binary);
    auto image = crt::readHdr(file);
    if (!image)
    {
        throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), L"Missing or unreadable room picture");
    }
    return std::move(*image);
}

// Layout must match the cbuffer in shaders/params.slang.
// How far the coating's mottle swings the light: off, low, medium, high.
constexpr float kGrain[] = {0.0f, 0.015f, 0.03f, 0.06f};

struct FrameParams
{
    float crop[4];
    float sizes[4];
    float target[4];
    float ui[4];
    float mask[4];
    float spot[4];
    float light[4];
    float colour[3][4];
    float view[4];
    float glass[4];
    float room[4];
    float picture[4];
    float carrier[4];
    float rf[4];
    float bands[4];
    float faults[4];
    float faults2[4];
    float power[4];
    float collapse[4];
    float supply[4];
    float trail[4];
    float standard[4];
    float colourFilter[4];
    float unit[4];
    float edge[4];
    float phosphor[4];
    float wear[4];
    float label[4];
    float tuning[4];
    float colourError[4];
    float slotEnds[4]; // rounding, triad pitch over slot pitch
    float lens[4];     // centre.xy, radius, button lit
    float tone[4];     // linear light out, which tone map, 1 / white point squared
    float drive[4];    // gain on each gun's voltage
    float overscan[4]; // share hidden at each side, and at the top and bottom
    float chromaTaps[crt::ChromaTaps::kMost];
};

// Halation is computed on a coarse grid over the picture: it is wide and soft.
constexpr UINT kHaloWidth = 160, kHaloHeight = 120;
constexpr int kHaloRadius = 36;

} // namespace

void Renderer::initDevice()
{
    check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, device_.put(),
                                    nullptr, context_.put()));

    auto vs = loadShader(L"vsMain.cso");
    check_hresult(device_->CreateVertexShader(vs.data(), vs.size(), nullptr, vertexShader_.put()));
    const std::pair<const wchar_t*, ID3D11PixelShader**> pixelShaders[]{{L"signalMain.cso", signalShader_.put()},
                                                                        {L"linesMain.cso", linesShader_.put()},
                                                                        {L"tubeMain.cso", tubeShader_.put()},
                                                                        {L"haloEmissionMain.cso", haloEmissionShader_.put()},
                                                                        {L"haloMain.cso", haloShader_.put()},
                                                                        {L"encodeMain.cso", encodeShader_.put()},
                                                                        {L"decodeMain.cso", decodeShader_.put()},
                                                                        {L"supplyMain.cso", supplyShader_.put()},
                                                                        {L"trailMain.cso", trailShader_.put()},
                                                                        {L"domeMain.cso", domeShader_.put()},
                                                                        {L"burnMain.cso", burnShader_.put()},
                                                                        {L"faceMain.cso", faceShader_.put()},
                                                                        {L"bloomAcrossMain.cso", bloomAcrossShader_.put()},
                                                                        {L"bloomDownMain.cso", bloomDownShader_.put()}};
    for (auto [name, shader] : pixelShaders)
    {
        auto code = loadShader(name);
        check_hresult(device_->CreatePixelShader(code.data(), code.size(), nullptr, shader));
    }

    D3D11_BUFFER_DESC buffer{sizeof(FrameParams), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    check_hresult(device_->CreateBuffer(&buffer, nullptr, constants_.put()));

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    check_hresult(device_->CreateSamplerState(&sampler, sampler_.put()));

    const crt::HdrImage picture = loadRoom();
    D3D11_TEXTURE2D_DESC desc{UINT(picture.width),   UINT(picture.height),       1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, {1, 0},
                              D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{picture.rgba.data(), UINT(picture.width) * 16, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    check_hresult(device_->CreateShaderResourceView(texture.get(), nullptr, panorama_.put()));
    roomMean_ = picture.meanLuminance;
}

void Renderer::prepareGlass(const crt::Tube& tube)
{
    const std::array<float, 6> shape{tube.widthMm, tube.heightMm, tube.thicknessMm, tube.index, tube.transmission, tube.phosphorAlbedo};
    if (kernelView_ && shape == kernelShape_)
    {
        return;
    }
    kernelShape_ = shape;
    kernelView_ = nullptr;
    const auto kernel = crt::halationKernel(tube, tube.widthMm / kHaloWidth, tube.heightMm / kHaloHeight, kHaloRadius);
    halationTotal_ = kernel.total;
    halationTruncated_ = kernel.truncated;
    D3D11_TEXTURE2D_DESC desc{kHaloRadius + 1, kHaloRadius + 1, 1, 1, DXGI_FORMAT_R32_FLOAT, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{kernel.value.data(), (kHaloRadius + 1) * sizeof(float), 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    check_hresult(device_->CreateShaderResourceView(texture.get(), nullptr, kernelView_.put()));
}

void Renderer::attachWindow(HWND hwnd)
{
    auto dxgiDevice = device_.as<IDXGIDevice1>();
    winrt::com_ptr<IDXGIAdapter> adapter;
    check_hresult(dxgiDevice->GetAdapter(adapter.put()));
    winrt::com_ptr<IDXGIFactory2> factory;
    check_hresult(adapter->GetParent(IID_PPV_ARGS(factory.put())));

    RECT client{};
    GetClientRect(hwnd, &client);
    width_ = client.right;
    height_ = client.bottom;

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width_;
    desc.Height = height_;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    // Lets drawing wait for the screen without blocking the message loop.
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    check_hresult(factory->CreateSwapChainForComposition(device_.get(), &desc, nullptr, swapChain_.put()));

    auto waitable = swapChain_.as<IDXGISwapChain2>();
    check_hresult(waitable->SetMaximumFrameLatency(1));
    frameSlot_ = waitable->GetFrameLatencyWaitableObject();

    // DirectComposition lets a click-through (layered) window show a flip-model swap chain.
    check_hresult(DCompositionCreateDevice(dxgiDevice.get(), IID_PPV_ARGS(composition_.put())));
    check_hresult(composition_->CreateTargetForHwnd(hwnd, TRUE, target_.put()));
    check_hresult(composition_->CreateVisual(visual_.put()));
    check_hresult(visual_->SetContent(swapChain_.get()));
    check_hresult(target_->SetRoot(visual_.get()));
    check_hresult(composition_->Commit());
}

void Renderer::resize(UINT width, UINT height)
{
    if (!swapChain_ || width == 0 || height == 0 || (width == width_ && height == height_))
    {
        return;
    }
    renderTarget_ = nullptr;
    context_->ClearState();
    check_hresult(swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT));
    width_ = width;
    height_ = height;
}

void Renderer::setSource(ID3D11Texture2D* frame)
{
    D3D11_TEXTURE2D_DESC desc;
    frame->GetDesc(&desc);
    if (!source_ || desc.Width != sourceDesc_.Width || desc.Height != sourceDesc_.Height)
    {
        sourceView_ = nullptr;
        source_ = nullptr;
        sourceDesc_ = desc;
        sourceDesc_.Usage = D3D11_USAGE_DEFAULT;
        sourceDesc_.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        sourceDesc_.CPUAccessFlags = 0;
        sourceDesc_.MiscFlags = 0;
        check_hresult(device_->CreateTexture2D(&sourceDesc_, nullptr, source_.put()));
        check_hresult(device_->CreateShaderResourceView(source_.get(), nullptr, sourceView_.put()));
    }
    context_->CopyResource(source_.get(), frame);
}

void Renderer::setSourcePixels(const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{bgra.data(), width * 4, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    setSource(texture.get());
}

void Renderer::ensure(Buffer& buffer, UINT width, UINT height)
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

void Renderer::pass(ID3D11PixelShader* shader, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output, UINT width, UINT height,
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

void Renderer::render(ID3D11RenderTargetView* output, UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    const float signalWidth = float(settings.signalWidth);
    // Static comes out of the tuner, so while there is any the set is on its aerial input.
    const crt::Connection connection = view.snow > 0 ? crt::Connection::Rf : settings.connection;
    const bool encoded = connection != crt::Connection::Rgb;
    // Samples along each line as they reach the video amplifier.
    crt::Signal signal = crt::signalFor(settings.standard);
    // Interlaced PAL has 312.5 lines a field, which moves its colour phase on differently.
    if (settings.interlacing() && signal.pal)
    {
        signal.fieldPhaseStep = 0.375;
    }
    const UINT lineSamples = encoded ? signal.samplesPerLine : settings.signalWidth;
    const float lineScale = float(settings.signalHeight) / 240.0f;
    const crt::Rf rf;
    const crt::Defects faults = crt::withWear(crt::defectsFor(settings.condition), settings.wearPercent / 100.0f);
    const crt::PowerState& power = view.power;
    // The supply answers over some tens of milliseconds; trails fade once per field.
    const float smoothing = float(1.0 - std::exp(-view.seconds / 0.06));
    const float fields = float(view.seconds * signal.fieldsPerSecond);
    const double lumaHz = connection == crt::Connection::Rf ? signal.rfLumaHz : signal.lumaHz;
    const bool card = view.card && cardView_;
    ID3D11ShaderResourceView* const picture = card ? cardView_.get() : sourceView_.get();
    const bool mapped = settings.toneExposure > 0;
    // Bloom goes with the tone map. Its sigma is 0.3 of a scanline, in output pixels.
    const bool bloomed = mapped && settings.bloom && !view.linear && settings.enabled && !view.testPattern;
    const float bloomSigma = bloomed ? 0.3f * float(height) / float(settings.signalHeight) : 0.0f;
    const bool rowToLine = sourceRowsPerLine(view, settings) > 0;
    FrameParams p{
        {view.cropOrigin[0], view.cropOrigin[1], view.cropSize[0], view.cropSize[1]},
        {card ? float(cardWidth_) : sourceWidth(), card ? float(cardHeight_) : sourceHeight(), signalWidth, float(settings.signalHeight)},
        {float(width), float(height), view.borderWidth, view.testPattern ? 1.0f : 0.0f},
        {view.outline, float(view.activeZone), view.uiScale, settings.enabled ? 1.0f : 0.0f},
        // Dots are on a triangular lattice, so both directions are counted in the same pitch.
        {tube.widthMm / tube.triadPitchMm, tube.heightMm / (tube.mask == crt::Mask::Dot ? tube.triadPitchMm : tube.slotPitchMm), tube.stripeFill,
         tube.slotFill},
        {tube.spotDark * lineScale, tube.spotBright * lineScale, tube.spotHorizontal * lineSamples, tube.videoAmp * lineSamples},
        // The tone map's exposure was chosen by eye for a set of 100 nits; others go by their own.
        {settings.exposure * (mapped ? settings.toneExposure * tube.whiteNits / 100.0f : 1.0f),
         // Interlaced: how far this field's lines lie below where progressive ones would.
         settings.interlacing() ? (view.field % 2 ? 0.25f : -0.25f) : 0.0f,
         // Rolling scan (emulated): depth, and one sweep every two seconds. Kept far below the
         // 3 flashes a second that can trouble people with photosensitive epilepsy.
         settings.rollingScan ? 0.35f : 0.0f, float(std::fmod(view.time * 0.5, 1.0))},
        {},
        {float(2.0 * crt::apparentHalfSize(tube, tube.widthMm / 2, tube.faceplate == crt::Faceplate::Flat)),
         float(2.0 * crt::apparentHalfSize(tube, tube.heightMm / 2, tube.faceplate != crt::Faceplate::Spherical)), tube.viewingDistanceMm, tube.faceRadiusMm},
        {tube.thicknessMm, tube.index, settings.curved ? 1.0f : 0.0f, settings.halation ? 1.0f : 0.0f},
        // Radiance relative to the tube's white.
        {settings.room == 2   ? 0.25f
         : settings.room == 1 ? 0.01f
                              : 0.0f,
         // Scales the panorama so that its average light is the room's.
         (settings.room == 2   ? 0.25f
          : settings.room == 1 ? 0.01f
                               : 0.0f) /
             roomMean_,
         tube.transmission, tube.phosphorAlbedo},
        {tube.widthMm, tube.heightMm, float(kHaloRadius), float(lineSamples)},
        {float(signal.subcarrierHz / signal.sampleHz()), float(signal.fieldPhase(view.field)), float(connection), float(view.field % 997)},
        {rf.noise, rf.ghost, float(rf.ghostSeconds * signal.sampleHz()), rf.soundBeat},
        {float(lumaHz / signal.sampleHz()), float(signal.decodeChromaHz / signal.sampleHz()), view.separateFrames ? 1.0f : 0.0f, view.frameOpacity},
        {faults.convergenceMm / tube.widthMm, faults.defocus, faults.breathing, faults.limiter},
        {faults.pincushion, faults.tilt, faults.hum, faults.jitterPixels / signalWidth},
        {power.width, power.height, power.brightness, power.degauss},
        {power.glow, power.radius, power.split, float(std::fmod(view.time, 1000.0) * signal.mainsHz / 50.0)},
        {smoothing, 0.0f, float(signal.soundBeatHz / signal.subcarrierHz), rowToLine ? view.enlarged : 0.0f},
        {settings.trails ? std::pow(tube.persistence[0], fields) : 0.0f, settings.trails ? std::pow(tube.persistence[1], fields) : 0.0f,
         settings.trails ? std::pow(tube.persistence[2], fields) : 0.0f, view.full ? 1.0f : 0.0f},
        {float(signal.linePhase), signal.pal ? 1.0f : 0.0f, float(signal.encodeFirstHz / signal.sampleHz()), float(signal.encodeSecondHz / signal.sampleHz())},
        {},
        {float(tube.mask), float(tube.faceplate), float(tube.damperWires)},
        // Only a window can be seen through; a saved picture is black to its edges.
        {view.shadow && settings.softEdge ? shadowWidthMm(tube) : 0.0f, view.buttons, view.kept[0], view.kept[1]},
        // Strengths are assumed: none of these has a measured figure for a particular set.
        {settings.saturation ? 0.06f : 0.0f, settings.saturation ? 0.12f : 0.0f, settings.scatter ? 0.02f : 0.0f, kGrain[std::clamp(settings.grain, 0, 3)]},
        // Doming: how far the colour strays. Burn-in: light lost after long use. The tail: the
        // level it starts from, and what is left of it after this frame.
        {settings.doming ? 0.3f : 0.0f, settings.burnIn ? 0.3f : 0.0f, settings.faintTail ? 0.0015f : 0.0f, float(std::exp(-view.seconds / 0.4))},
        {view.label[0], view.label[1], view.label[2], view.label[3]},
        // The IF passes the video band and the 0.75 MHz left of the other sideband; each of
        // the two parts of the noise is low-passed at half of that.
        {view.snow, view.muted, float(0.5 * (signal.rfLumaHz + 0.75e6) / signal.sampleHz()), float(view.trueSize)},
        {faults.phaseError, 1.0f - faults.delayLoss, faults.delayPhase, view.readout ? 1.0f : 0.0f},
        {tube.slotRound, tube.triadPitchMm / tube.slotPitchMm, 0.0f, 0.0f},
        {view.lens[0], view.lens[1], view.lens[2], view.magnify ? 1.0f : 0.0f},
        {view.linear ? 1.0f : 0.0f,
         mapped                ? 2.0f
         : view.toneWhite >= 0 ? 1.0f
                               : 0.0f,
         view.toneWhite > 0 ? 1.0f / (view.toneWhite * view.toneWhite) : 0.0f, bloomSigma},
        {settings.drive[0] / 100.0f, settings.drive[1] / 100.0f, settings.drive[2] / 100.0f, 0.0f},
        {settings.overscan ? tube.overscanAcross / 100 : 0.0f, settings.overscan ? tube.overscanDown / 100 : 0.0f, 0.0f, 0.0f}};
    if (settings.bleed)
    {
        const crt::ChromaTaps taps = crt::chromaTaps(crt::kColourCircuits[settings.bleed - 1], signal.sampleHz());
        p.colourFilter[0] = float(taps.first);
        p.colourFilter[1] = float(taps.count);
        std::copy(taps.weight.begin(), taps.weight.end(), p.chromaTaps);
    }
    const auto matrix = crt::phosphorToSrgb(tube.phosphor, settings.white9300K ? crt::kWhite9300K : crt::kWhiteD65);
    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 3; ++column)
        {
            p.colour[row][column] = float(matrix[row][column]);
        }
    }
    context_->UpdateSubresource(constants_.get(), 0, nullptr, &p, 0, 0);

    ID3D11Buffer* buffers[]{constants_.get()};
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vertexShader_.get(), nullptr, 0);
    context_->PSSetConstantBuffers(0, 1, buffers);
    ID3D11SamplerState* samplers[]{sampler_.get()};
    context_->PSSetSamplers(0, 1, samplers);

    ID3D11ShaderResourceView* lettering[]{view.caption ? captionView_.get() : nullptr};
    context_->PSSetShaderResources(6, 1, lettering);
    ID3D11ShaderResourceView* named[]{view.label[2] > 0 ? labelView_.get() : nullptr};
    context_->PSSetShaderResources(7, 1, named);
    ID3D11ShaderResourceView* last = picture;
    ID3D11ShaderResourceView* halo = nullptr;
    ID3D11ShaderResourceView* current = nullptr;
    if (settings.enabled && !view.testPattern)
    {
        ensure(signal_, settings.signalWidth, settings.signalHeight);
        ensure(lines_, width, settings.signalHeight);
        pass(signalShader_.get(), picture, signal_.target.get(), signal_.width, signal_.height);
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
            stage.wear[0] = domeFresh_ ? 1.0f : float(1.0 - std::exp(-view.seconds / 3.0));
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
            burnWaited_ = made ? 0.0 : burnWaited_ + view.seconds;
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
    pass(tubeShader_.get(), last, output, width, height, halo, current);
    ID3D11ShaderResourceView* none[]{nullptr, nullptr};
    context_->PSSetShaderResources(4, 2, none); // the next frame draws into them
    context_->PSSetShaderResources(8, 2, none);
}

UINT Renderer::lastPresentId()
{
    UINT id = 0;
    swapChain_->GetLastPresentCount(&id);
    return id;
}

bool Renderer::shownFrame(UINT& presentId, long long& qpc)
{
    DXGI_FRAME_STATISTICS statistics{};
    if (FAILED(swapChain_->GetFrameStatistics(&statistics)) || !statistics.SyncQPCTime.QuadPart)
    {
        return false;
    }
    presentId = statistics.PresentCount;
    qpc = statistics.SyncQPCTime.QuadPart;
    return true;
}

double Renderer::videoMemoryBytes()
{
    winrt::com_ptr<IDXGIAdapter> adapter;
    check_hresult(device_.as<IDXGIDevice>()->GetAdapter(adapter.put()));
    DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
    check_hresult(adapter.as<IDXGIAdapter3>()->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory));
    return double(memory.CurrentUsage);
}

bool Renderer::readyForFrame()
{
    // Checking first keeps the count of queued frames right: a slot taken must be used.
    return sourceView_ && WaitForSingleObjectEx(frameSlot_, 0, FALSE) == WAIT_OBJECT_0;
}

void Renderer::setCard(const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{bgra.data(), width * 4, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    cardView_ = nullptr;
    check_hresult(device_->CreateShaderResourceView(texture.get(), nullptr, cardView_.put()));
    cardWidth_ = width;
    cardHeight_ = height;
}

void Renderer::setCaption(const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{bgra.data(), width * 4, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    captionView_ = nullptr;
    check_hresult(device_->CreateShaderResourceView(texture.get(), nullptr, captionView_.put()));
}

void Renderer::setLabel(const std::wstring& name, const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    D3D11_SUBRESOURCE_DATA data{bgra.data(), width * 4, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    labelView_ = nullptr;
    check_hresult(device_->CreateShaderResourceView(texture.get(), nullptr, labelView_.put()));
    labelName_ = name;
}

void Renderer::draw(const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    if (!sourceView_)
    {
        return;
    }
    if (!renderTarget_)
    {
        winrt::com_ptr<ID3D11Texture2D> back;
        check_hresult(swapChain_->GetBuffer(0, IID_PPV_ARGS(back.put())));
        check_hresult(device_->CreateRenderTargetView(back.get(), nullptr, renderTarget_.put()));
    }
    render(renderTarget_.get(), width_, height_, view, tube, settings);
    // Interval 0: a frame still waiting for the screen is replaced by this newer one rather than
    // shown first. The compositor shows whole frames either way, so nothing tears.
    check_hresult(swapChain_->Present(0, 0));
}

std::vector<std::uint8_t> Renderer::drawImage(UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings, double& gpuMs,
                                              bool once)
{
    // A reference render keeps each channel as a float, so that nothing is rounded or clipped.
    const size_t bytes = view.linear ? 16 : 4;
    D3D11_TEXTURE2D_DESC desc{
        width, height, 1, 1, view.linear ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET,
        0,     0};
    winrt::com_ptr<ID3D11Texture2D> image, staging;
    check_hresult(device_->CreateTexture2D(&desc, nullptr, image.put()));
    winrt::com_ptr<ID3D11RenderTargetView> output;
    check_hresult(device_->CreateRenderTargetView(image.get(), nullptr, output.put()));

    const int kWarmUp = once ? 0 : 5, kTimed = once ? 1 : 60;
    winrt::com_ptr<ID3D11Query> disjoint, begin, end;
    D3D11_QUERY_DESC query{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
    check_hresult(device_->CreateQuery(&query, disjoint.put()));
    query.Query = D3D11_QUERY_TIMESTAMP;
    check_hresult(device_->CreateQuery(&query, begin.put()));
    check_hresult(device_->CreateQuery(&query, end.put()));

    for (int i = 0; i < kWarmUp; ++i)
    {
        render(output.get(), width, height, view, tube, settings);
    }
    context_->Begin(disjoint.get());
    context_->End(begin.get());
    for (int i = 0; i < kTimed; ++i)
    {
        render(output.get(), width, height, view, tube, settings);
    }
    context_->End(end.get());
    context_->End(disjoint.get());

    auto wait = [this](ID3D11Query* q, auto& value)
    {
        while (context_->GetData(q, &value, sizeof(value), 0) == S_FALSE)
        {
            Sleep(1);
        }
    };
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
    UINT64 first = 0, last = 0;
    wait(disjoint.get(), clock);
    wait(begin.get(), first);
    wait(end.get(), last);
    gpuMs = clock.Disjoint ? -1.0 : 1000.0 * double(last - first) / double(clock.Frequency) / kTimed;

    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    check_hresult(device_->CreateTexture2D(&desc, nullptr, staging.put()));
    context_->CopyResource(staging.get(), image.get());
    D3D11_MAPPED_SUBRESOURCE mapped;
    check_hresult(context_->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    std::vector<std::uint8_t> pixels(size_t(width) * height * bytes);
    for (UINT y = 0; y < height; ++y)
    {
        std::memcpy(pixels.data() + size_t(y) * width * bytes, static_cast<const std::uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch,
                    size_t(width) * bytes);
    }
    context_->Unmap(staging.get(), 0);
    return pixels;
}

crt::PixelGrid Renderer::pixelGrid(RECT region)
{
    if (!source_ || region.left < 0 || region.top < 0 || region.right > LONG(sourceDesc_.Width) || region.bottom > LONG(sourceDesc_.Height) ||
        region.right <= region.left || region.bottom <= region.top)
    {
        return {};
    }
    D3D11_TEXTURE2D_DESC desc = sourceDesc_;
    desc.Width = region.right - region.left;
    desc.Height = region.bottom - region.top;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::com_ptr<ID3D11Texture2D> staging;
    check_hresult(device_->CreateTexture2D(&desc, nullptr, staging.put()));
    D3D11_BOX box{UINT(region.left), UINT(region.top), 0, UINT(region.right), UINT(region.bottom), 1};
    context_->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, source_.get(), 0, &box);
    D3D11_MAPPED_SUBRESOURCE mapped;
    check_hresult(context_->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    const auto grid = crt::findPixelGrid(static_cast<const std::uint8_t*>(mapped.pData), int(desc.Width), int(desc.Height), int(mapped.RowPitch));
    context_->Unmap(staging.get(), 0);
    return grid;
}

double Renderer::magentaFraction(RECT region)
{
    if (!source_)
    {
        return -1.0;
    }
    region.left = std::max(region.left, LONG(0));
    region.top = std::max(region.top, LONG(0));
    region.right = std::min(region.right, LONG(sourceDesc_.Width));
    region.bottom = std::min(region.bottom, LONG(sourceDesc_.Height));
    if (region.right <= region.left || region.bottom <= region.top)
    {
        return -1.0;
    }

    D3D11_TEXTURE2D_DESC desc = sourceDesc_;
    desc.Width = region.right - region.left;
    desc.Height = region.bottom - region.top;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::com_ptr<ID3D11Texture2D> staging;
    check_hresult(device_->CreateTexture2D(&desc, nullptr, staging.put()));

    D3D11_BOX box{UINT(region.left), UINT(region.top), 0, UINT(region.right), UINT(region.bottom), 1};
    context_->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, source_.get(), 0, &box);

    D3D11_MAPPED_SUBRESOURCE mapped;
    check_hresult(context_->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    size_t matches = 0;
    for (UINT y = 0; y < desc.Height; ++y)
    {
        auto row = static_cast<const unsigned char*>(mapped.pData) + y * mapped.RowPitch;
        for (UINT x = 0; x < desc.Width; ++x)
        {
            const unsigned char* bgra = row + x * 4;
            // Loose thresholds allow for night light and colour management.
            if (bgra[0] > 200 && bgra[1] < 55 && bgra[2] > 200)
            {
                ++matches;
            }
        }
    }
    context_->Unmap(staging.get(), 0);
    return double(matches) / (double(desc.Width) * desc.Height);
}

} // namespace crt
