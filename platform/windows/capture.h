#pragma once
#include <windows.h>
#include <d3d11.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

class Renderer;

// Windows.Graphics.Capture of one monitor.
class MonitorCapture {
public:
    MonitorCapture() = default;
    MonitorCapture(const MonitorCapture&) = delete;
    MonitorCapture& operator=(const MonitorCapture&) = delete;
    ~MonitorCapture();

    // frameEvent is signalled whenever a new frame is waiting.
    void start(HMONITOR monitor, ID3D11Device* device, HANDLE frameEvent);
    void stop();
    // Hands the newest waiting frame to the renderer.
    bool poll(Renderer& renderer);

private:
    winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice device_{nullptr};
    winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool pool_{nullptr};
    winrt::Windows::Graphics::Capture::GraphicsCaptureSession session_{nullptr};
    winrt::Windows::Graphics::SizeInt32 size_{};
};
