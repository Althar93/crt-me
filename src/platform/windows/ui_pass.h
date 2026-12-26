#pragma once
// Draws the program's own marks over the tube's picture: handles, frames, buttons and the like
// (shaders/ui/overlay.slang).
#include <d3d11.h>
#include <winrt/base.h>

#include "renderer/d3d11/tube_renderer.h"

namespace crt
{

struct View;

class UiPass
{
  public:
    void create(ID3D11Device* device, const ShaderLoader& shader);
    // label is the hovered button's name, drawn where View::label says; may be null.
    void draw(const View& view, ID3D11ShaderResourceView* label, ID3D11RenderTargetView* output, UINT width, UINT height);

  private:
    winrt::com_ptr<ID3D11DeviceContext> context_;
    winrt::com_ptr<ID3D11VertexShader> vertexShader_;
    winrt::com_ptr<ID3D11PixelShader> pixelShader_;
    winrt::com_ptr<ID3D11Buffer> constants_;
    winrt::com_ptr<ID3D11BlendState> over_; // premultiplied, on top of what is there
};

} // namespace crt
