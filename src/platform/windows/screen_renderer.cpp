#include "platform/windows/screen_renderer.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

using winrt::check_hresult;

namespace crt
{

namespace
{

// The compiled shader beside the program.
std::vector<char> loadShader(const char* entry)
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::ifstream file(std::filesystem::path(exe).parent_path() / L"shaders" / (std::string(entry) + ".cso"), std::ios::binary);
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

} // namespace

void Renderer::initDevice()
{
    check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, device_.put(),
                                    nullptr, context_.put()));
    tube_.create(device_.get(), loadShader, loadRoom());
    ui_.create(device_.get(), loadShader);
}

void Renderer::attachWindow(HWND hwnd)
{
    presenter_.attach(device_.get(), hwnd);
}

void Renderer::resize(UINT width, UINT height)
{
    presenter_.resize(width, height);
}

UINT Renderer::lastPresentId()
{
    return presenter_.lastPresentId();
}

bool Renderer::shownFrame(UINT& presentId, long long& qpc)
{
    return presenter_.shownFrame(presentId, qpc);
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
    return sourceView_ && presenter_.ready();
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

void Renderer::render(ID3D11RenderTargetView* output, UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    const bool card = view.card && cardView_;
    TubeTargets targets;
    targets.picture = card ? cardView_.get() : sourceView_.get();
    targets.pictureWidth = card ? float(cardWidth_) : sourceWidth();
    targets.pictureHeight = card ? float(cardHeight_) : sourceHeight();
    targets.lettering = view.caption ? captionView_.get() : nullptr;
    targets.output = output;
    targets.width = width;
    targets.height = height;
    tube_.render(targets, view, tube, settings);
    ui_.draw(view, labelView_.get(), output, width, height);
}

void Renderer::draw(const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    if (!sourceView_)
    {
        return;
    }
    render(presenter_.target(), presenter_.width(), presenter_.height(), view, tube, settings);
    presenter_.present();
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
