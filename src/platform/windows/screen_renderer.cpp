#include "platform/windows/screen_renderer.h"

#include <dxgi1_4.h>

#include <vulkan/vulkan_win32.h>

#include <algorithm>
#include <chrono>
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
    std::ifstream file(std::filesystem::path(exe).parent_path() / L"shaders" / (std::string(entry) + ".spv"), std::ios::binary);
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
    // Textures can only be shared on one graphics card, so Vulkan takes the one Direct3D is on.
    winrt::com_ptr<IDXGIAdapter> adapter;
    check_hresult(device_.as<IDXGIDevice>()->GetAdapter(adapter.put()));
    DXGI_ADAPTER_DESC card{};
    check_hresult(adapter->GetDesc(&card));
    const char* sharing[]{VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME};
    vulkan_.gpu = createGpu(reinterpret_cast<const std::uint8_t*>(&card.AdapterLuid), sharing);

    fence_.create(device_.get(), vulkan_.gpu);
    commands_.create(vulkan_.gpu);
    timer_.create(vulkan_.gpu, std::uint32_t(crt::kStages));
    VkCommandBuffer commands = commands_.begin();
    tube_.create(vulkan_.gpu, commands, loadShader, loadRoom());
    ui_.create(vulkan_.gpu, commands, loadShader);
    commands_.submit();
    commands_.wait();
}

void Renderer::attachWindow(HWND hwnd)
{
    presenter_.attach(device_.get(), hwnd);
    sizeOutput();
}

void Renderer::resize(UINT width, UINT height)
{
    presenter_.resize(width, height);
    sizeOutput();
}

void Renderer::sizeOutput()
{
    if (presenter_.width() != output_.width() || presenter_.height() != output_.height())
    {
        commands_.wait();
        output_.create(device_.get(), vulkan_.gpu, presenter_.width(), presenter_.height());
    }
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
    if (desc.Width != source_.width() || desc.Height != source_.height())
    {
        commands_.wait();
        source_.create(device_.get(), vulkan_.gpu, desc.Width, desc.Height);
    }
    context_->CopyResource(source_.texture(), frame);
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
    return source_.view() && presenter_.ready();
}

void Renderer::upload(GpuImage& image, const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    VkCommandBuffer commands = commands_.begin();
    GpuBuffer pixels;
    pixels.create(vulkan_.gpu, bgra.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(pixels.data(), bgra.data(), bgra.size());
    image.create(vulkan_.gpu, commands, width, height, VK_FORMAT_B8G8R8A8_UNORM);
    image.copyFrom(commands, pixels.buffer());
    commands_.submit();
    commands_.wait();
}

void Renderer::setCard(const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    upload(card_, bgra, width, height);
}

void Renderer::setCaption(const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    upload(caption_, bgra, width, height);
}

void Renderer::setChart(const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    if (bgra.empty())
    {
        commands_.wait();
        chart_.reset();
        return;
    }
    upload(chart_, bgra, width, height);
}

void Renderer::setLabel(const std::wstring& name, const std::vector<std::uint8_t>& bgra, UINT width, UINT height)
{
    upload(label_, bgra, width, height);
    labelName_ = name;
}

void Renderer::render(VkCommandBuffer commands, VkImageView output, VkFormat format, std::uint32_t width, std::uint32_t height, const View& view,
                      const crt::Tube& tube, const crt::Settings& settings, GpuTimer* timer)
{
    const bool card = view.card && card_.view();
    TubeTargets targets;
    targets.picture = card ? card_.view() : source_.view();
    targets.pictureWidth = card ? float(card_.width()) : sourceWidth();
    targets.pictureHeight = card ? float(card_.height()) : sourceHeight();
    targets.lettering = view.caption ? caption_.view() : VK_NULL_HANDLE;
    targets.output = output;
    targets.format = format;
    targets.width = width;
    targets.height = height;
    targets.timer = timer;
    tube_.render(commands, targets, view, tube, settings);
    ui_.draw(commands, view, label_.view(), chart_.view(), output, format, width, height);
    if (timer)
    {
        timer->mark(commands, std::uint32_t(crt::Stage::Overlay));
    }
}

void Renderer::draw(const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    if (!source_.view())
    {
        return;
    }
    using Clock = std::chrono::steady_clock;
    Clock::time_point since = Clock::now();
    drawTimes_ = {};
    auto lap = [&](CpuStage stage)
    {
        const Clock::time_point now = Clock::now();
        drawTimes_[std::size_t(stage)] = std::chrono::duration<double, std::milli>(now - since).count();
        since = now;
    };
    VkCommandBuffer commands = commands_.begin();
    lap(CpuStage::Wait);
    collectTimes(); // the frame before has run by now
    GpuTimer* timer = view.readout ? &timer_ : nullptr;
    if (timer)
    {
        timer->start(commands);
    }
    source_.acquire(commands);
    output_.acquire(commands);
    render(commands, output_.view(), VK_FORMAT_B8G8R8A8_UNORM, output_.width(), output_.height(), view, tube, settings, timer);
    output_.release(commands);
    source_.release(commands);
    lap(CpuStage::Record);
    fence_.run(commands_);
    lap(CpuStage::Submit);
    presenter_.present(output_.texture());
    lap(CpuStage::Present);
}

std::vector<std::uint8_t> Renderer::drawImage(UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings, double& gpuMs,
                                              bool once)
{
    // A reference render keeps each channel as a float, so that nothing is rounded or clipped.
    const std::size_t bytes = view.linear ? 16 : 4;
    const VkFormat format = view.linear ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_B8G8R8A8_UNORM;
    const Gpu& gpu = vulkan_.gpu;
    const int kWarmUp = once ? 0 : 5, kTimed = once ? 1 : 60;

    VkQueryPoolCreateInfo queries{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2};
    VkQueryPool clock;
    check(vkCreateQueryPool(gpu.device, &queries, nullptr, &clock), "creating a timer");

    GpuImage image;
    GpuBuffer read;
    read.create(gpu, std::size_t(width) * height * bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    VkCommandBuffer commands = commands_.begin();
    image.create(gpu, commands, width, height, format);
    source_.acquire(commands);
    for (int i = 0; i < kWarmUp; ++i)
    {
        render(commands, image.view(), format, width, height, view, tube, settings);
    }
    vkCmdResetQueryPool(commands, clock, 0, 2);
    vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, clock, 0);
    for (int i = 0; i < kTimed; ++i)
    {
        render(commands, image.view(), format, width, height, view, tube, settings);
    }
    vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, clock, 1);
    source_.release(commands);
    image.copyTo(commands, read.buffer());
    fence_.run(commands_);
    commands_.wait();

    std::uint64_t ticks[2]{};
    check(vkGetQueryPoolResults(gpu.device, clock, 0, 2, sizeof(ticks), ticks, sizeof(ticks[0]), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT),
          "reading the timer");
    vkDestroyQueryPool(gpu.device, clock, nullptr);
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(gpu.physical, &properties);
    gpuMs = double(ticks[1] - ticks[0]) * properties.limits.timestampPeriod * 1e-6 / kTimed;

    const auto* pixels = static_cast<const std::uint8_t*>(read.data());
    return {pixels, pixels + std::size_t(width) * height * bytes};
}

void Renderer::collectTimes()
{
    if (timer_.read(times_.ms))
    {
        ++times_.frames;
    }
}

crt::StageTimes Renderer::takeStageTimes()
{
    commands_.wait();
    collectTimes();
    crt::StageTimes mean = times_;
    for (double& ms : mean.ms)
    {
        ms /= std::max(mean.frames, 1);
    }
    times_ = {};
    return mean;
}

crt::StageTimes Renderer::timeStages(UINT width, UINT height, const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    constexpr int kWarmUp = 5, kTimed = 60;
    takeStageTimes(); // start from nothing
    GpuImage image;
    for (int i = 0; i < kWarmUp + kTimed; ++i)
    {
        VkCommandBuffer commands = commands_.begin();
        if (i == 0)
        {
            image.create(vulkan_.gpu, commands, width, height, VK_FORMAT_B8G8R8A8_UNORM);
        }
        GpuTimer* timer = i < kWarmUp ? nullptr : &timer_;
        if (timer)
        {
            timer->start(commands);
        }
        source_.acquire(commands);
        render(commands, image.view(), VK_FORMAT_B8G8R8A8_UNORM, width, height, view, tube, settings, timer);
        source_.release(commands);
        fence_.run(commands_);
        commands_.wait();
        collectTimes();
    }
    return takeStageTimes();
}

crt::PixelGrid Renderer::pixelGrid(RECT region)
{
    if (!source_.view() || region.left < 0 || region.top < 0 || region.right > LONG(source_.width()) || region.bottom > LONG(source_.height()) ||
        region.right <= region.left || region.bottom <= region.top)
    {
        return {};
    }
    D3D11_TEXTURE2D_DESC desc;
    source_.texture()->GetDesc(&desc);
    desc.MiscFlags = 0;
    desc.Width = region.right - region.left;
    desc.Height = region.bottom - region.top;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::com_ptr<ID3D11Texture2D> staging;
    check_hresult(device_->CreateTexture2D(&desc, nullptr, staging.put()));
    D3D11_BOX box{UINT(region.left), UINT(region.top), 0, UINT(region.right), UINT(region.bottom), 1};
    context_->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, source_.texture(), 0, &box);
    D3D11_MAPPED_SUBRESOURCE mapped;
    check_hresult(context_->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    const auto grid = crt::findPixelGrid(static_cast<const std::uint8_t*>(mapped.pData), int(desc.Width), int(desc.Height), int(mapped.RowPitch));
    context_->Unmap(staging.get(), 0);
    return grid;
}

double Renderer::magentaFraction(RECT region)
{
    if (!source_.view())
    {
        return -1.0;
    }
    region.left = std::max(region.left, LONG(0));
    region.top = std::max(region.top, LONG(0));
    region.right = std::min(region.right, LONG(source_.width()));
    region.bottom = std::min(region.bottom, LONG(source_.height()));
    if (region.right <= region.left || region.bottom <= region.top)
    {
        return -1.0;
    }

    D3D11_TEXTURE2D_DESC desc;
    source_.texture()->GetDesc(&desc);
    desc.MiscFlags = 0;
    desc.Width = region.right - region.left;
    desc.Height = region.bottom - region.top;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::com_ptr<ID3D11Texture2D> staging;
    check_hresult(device_->CreateTexture2D(&desc, nullptr, staging.put()));

    D3D11_BOX box{UINT(region.left), UINT(region.top), 0, UINT(region.right), UINT(region.bottom), 1};
    context_->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, source_.texture(), 0, &box);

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
