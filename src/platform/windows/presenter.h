#pragma once
// Puts finished frames on the see-through window: a swap chain shown through DirectComposition.
#include <windows.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_4.h>
#include <winrt/base.h>

namespace crt
{

class Presenter
{
  public:
    void attach(ID3D11Device* device, HWND window);
    void resize(UINT width, UINT height);
    // Whether the screen can take another frame. A true result must be followed by present().
    bool ready();
    ID3D11RenderTargetView* target(); // what to draw the next frame into
    void present();
    // For the benchmark: which present was made last, and when one reached the screen.
    UINT lastPresentId();
    bool shownFrame(UINT& presentId, long long& qpc);

    UINT width() const
    {
        return width_;
    }
    UINT height() const
    {
        return height_;
    }

  private:
    winrt::com_ptr<ID3D11Device> device_;
    winrt::com_ptr<IDXGISwapChain1> swapChain_;
    HANDLE frameSlot_ = nullptr; // signalled when a frame may be queued
    winrt::com_ptr<IDCompositionDevice> composition_;
    winrt::com_ptr<IDCompositionTarget> target_;
    winrt::com_ptr<IDCompositionVisual> visual_;
    winrt::com_ptr<ID3D11RenderTargetView> renderTarget_;
    UINT width_ = 0, height_ = 0;
};

} // namespace crt
