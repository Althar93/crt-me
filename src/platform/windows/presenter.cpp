#include "platform/windows/presenter.h"

using winrt::check_hresult;

namespace crt
{

void Presenter::attach(ID3D11Device* device, HWND hwnd)
{
    device_.copy_from(device);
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

void Presenter::resize(UINT width, UINT height)
{
    if (!swapChain_ || width == 0 || height == 0 || (width == width_ && height == height_))
    {
        return;
    }
    renderTarget_ = nullptr;
    winrt::com_ptr<ID3D11DeviceContext> context;
    device_->GetImmediateContext(context.put());
    context->ClearState();
    check_hresult(swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT));
    width_ = width;
    height_ = height;
}

bool Presenter::ready()
{
    // Checking first keeps the count of queued frames right: a slot taken must be used.
    return WaitForSingleObjectEx(frameSlot_, 0, FALSE) == WAIT_OBJECT_0;
}

ID3D11RenderTargetView* Presenter::target()
{
    if (!renderTarget_)
    {
        winrt::com_ptr<ID3D11Texture2D> back;
        check_hresult(swapChain_->GetBuffer(0, IID_PPV_ARGS(back.put())));
        check_hresult(device_->CreateRenderTargetView(back.get(), nullptr, renderTarget_.put()));
    }
    return renderTarget_.get();
}

void Presenter::present()
{
    // Interval 0: a frame still waiting for the screen is replaced by this newer one rather than
    // shown first. The compositor shows whole frames either way, so nothing tears.
    check_hresult(swapChain_->Present(0, 0));
}

UINT Presenter::lastPresentId()
{
    UINT id = 0;
    swapChain_->GetLastPresentCount(&id);
    return id;
}

bool Presenter::shownFrame(UINT& presentId, long long& qpc)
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

} // namespace crt
