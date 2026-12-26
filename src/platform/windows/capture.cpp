#include "platform/windows/capture.h"
#include "platform/windows/screen_renderer.h"

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

using namespace winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
using winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;

namespace crt
{

MonitorCapture::~MonitorCapture()
{
    stop();
}

void MonitorCapture::start(HMONITOR monitor, ID3D11Device* device, HANDLE frameEvent)
{
    stop();

    winrt::com_ptr<IDXGIDevice> dxgi;
    winrt::check_hresult(device->QueryInterface(IID_PPV_ARGS(dxgi.put())));
    winrt::com_ptr<::IInspectable> inspectable;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.get(), inspectable.put()));
    device_ = inspectable.as<IDirect3DDevice>();

    auto interop = winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    winrt::check_hresult(interop->CreateForMonitor(monitor, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(item)));

    size_ = item.Size();
    pool_ = Direct3D11CaptureFramePool::CreateFreeThreaded(device_, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size_);
    pool_.FrameArrived([frameEvent](auto&&, auto&&) { SetEvent(frameEvent); });
    session_ = pool_.CreateCaptureSession(item);

    // The real cursor is drawn above the overlay, so capturing it too would show two.
    session_.IsCursorCaptureEnabled(false);
    try
    {
        session_.IsBorderRequired(false);
    }
    catch (const winrt::hresult_error&)
    {
        // Older Windows keeps the yellow border.
    }
    // Without this Windows hands over only about 36 frames a second of a 60 Hz screen.
    try
    {
        session_.MinUpdateInterval(std::chrono::milliseconds(1));
    }
    catch (const winrt::hresult_error&)
    {
        // Older Windows has no such setting.
    }
    session_.StartCapture();
}

void MonitorCapture::stop()
{
    if (session_)
    {
        session_.Close();
    }
    if (pool_)
    {
        pool_.Close();
    }
    session_ = nullptr;
    pool_ = nullptr;
}

bool MonitorCapture::poll(Renderer& renderer)
{
    if (!pool_)
    {
        return false;
    }

    Direct3D11CaptureFrame newest{nullptr};
    while (auto frame = pool_.TryGetNextFrame())
    {
        newest = frame;
    }
    if (!newest)
    {
        return false;
    }

    auto access = newest.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    winrt::com_ptr<ID3D11Texture2D> texture;
    winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(texture.put())));
    renderer.setSource(texture.get());
    frameTime_ = double(newest.SystemRelativeTime().count()) * 1e-7;

    auto size = newest.ContentSize();
    if (size.Width != size_.Width || size.Height != size_.Height)
    {
        size_ = size;
        newest = nullptr;
        pool_.Recreate(device_, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size_);
    }
    return true;
}

} // namespace crt
