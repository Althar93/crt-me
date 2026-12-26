#include "platform/windows/ui_pass.h"

#include "platform/windows/screen_renderer.h"

using winrt::check_hresult;

namespace crt
{

namespace
{

// Layout must match the cbuffer in shaders/ui/overlay.slang.
struct UiParams
{
    float target[4];
    float style[4];
    float state[4];
    float lens[4];
    float label[4];
    float flags[4];
};

} // namespace

void UiPass::create(ID3D11Device* device, const ShaderLoader& shader)
{
    device->GetImmediateContext(context_.put());
    auto vs = shader("vsOverlay");
    check_hresult(device->CreateVertexShader(vs.data(), vs.size(), nullptr, vertexShader_.put()));
    auto ps = shader("overlayMain");
    check_hresult(device->CreatePixelShader(ps.data(), ps.size(), nullptr, pixelShader_.put()));
    D3D11_BUFFER_DESC buffer{sizeof(UiParams), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    check_hresult(device->CreateBuffer(&buffer, nullptr, constants_.put()));
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE,
                             D3D11_BLEND_ONE,
                             D3D11_BLEND_INV_SRC_ALPHA,
                             D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ONE,
                             D3D11_BLEND_INV_SRC_ALPHA,
                             D3D11_BLEND_OP_ADD,
                             D3D11_COLOR_WRITE_ENABLE_ALL};
    check_hresult(device->CreateBlendState(&blend, over_.put()));
}

void UiPass::draw(const View& view, ID3D11ShaderResourceView* label, ID3D11RenderTargetView* output, UINT width, UINT height)
{
    const bool marked = view.testPattern || view.borderWidth > 0 || view.outline > 0 || view.separateFrames || view.buttons > 0 || view.lens[2] > 0;
    if (!marked)
    {
        return;
    }
    const UiParams p{{float(width), float(height), view.borderWidth, view.testPattern ? 1.0f : 0.0f},
                     {view.outline, float(view.activeZone), view.uiScale, view.separateFrames ? 1.0f : 0.0f},
                     {view.frameOpacity, view.buttons, view.full ? 1.0f : 0.0f, float(view.trueSize)},
                     {view.lens[0], view.lens[1], view.lens[2], view.magnify ? 1.0f : 0.0f},
                     {view.label[0], view.label[1], view.label[2], view.label[3]},
                     {view.readout ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f}};
    context_->UpdateSubresource(constants_.get(), 0, nullptr, &p, 0, 0);

    D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    ID3D11Buffer* buffers[]{constants_.get()};
    ID3D11ShaderResourceView* named[]{view.label[2] > 0 ? label : nullptr};
    context_->OMSetRenderTargets(1, &output, nullptr);
    context_->OMSetBlendState(over_.get(), nullptr, 0xffffffff);
    context_->RSSetViewports(1, &viewport);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vertexShader_.get(), nullptr, 0);
    context_->PSSetShader(pixelShader_.get(), nullptr, 0);
    context_->PSSetConstantBuffers(0, 1, buffers);
    context_->PSSetShaderResources(0, 1, named);
    context_->Draw(3, 0);
    ID3D11ShaderResourceView* none[]{nullptr};
    context_->PSSetShaderResources(0, 1, none);
    context_->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context_->OMSetRenderTargets(0, nullptr, nullptr);
}

} // namespace crt
