#include "renderer/tube_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace crt
{

void TubeRenderer::create(const Gpu& gpu, VkCommandBuffer commands, const ShaderLoader& shader, const HdrImage& room)
{
    gpu_ = gpu;
    passes_.create(gpu, commands, sizeof(FrameParams));
    const std::pair<const char*, VkPipeline*> passes[]{
        {"signalMain", &signalPass_},      {"linesMain", &linesPass_},   {"haloEmissionMain", &haloEmissionPass_},
        {"haloMain", &haloPass_},          {"encodeMain", &encodePass_}, {"decodeMain", &decodePass_},
        {"supplyMain", &supplyPass_},      {"trailMain", &trailPass_},   {"domeMain", &domePass_},
        {"burnMain", &burnPass_},          {"faceMain", &facePass_},     {"bloomAcrossMain", &bloomAcrossPass_},
        {"bloomDownMain", &bloomDownPass_}};
    for (auto [entry, pipeline] : passes)
    {
        *pipeline = passes_.pipeline(shader, "vsMain", entry, VK_FORMAT_R16G16B16A16_SFLOAT);
    }
    tubePass_ = passes_.pipeline(shader, "vsMain", "tubeMain", VK_FORMAT_B8G8R8A8_UNORM);
    linearTubePass_ = passes_.pipeline(shader, "vsMain", "tubeMain", VK_FORMAT_R32G32B32A32_SFLOAT);

    const std::size_t bytes = room.rgba.size() * sizeof(float);
    panoramaUpload_.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(panoramaUpload_.data(), room.rgba.data(), bytes);
    panorama_.create(gpu, commands, std::uint32_t(room.width), std::uint32_t(room.height), VK_FORMAT_R32G32B32A32_SFLOAT);
    panorama_.copyFrom(commands, panoramaUpload_.buffer());
    roomMean_ = room.meanLuminance;
}

void TubeRenderer::prepareGlass(VkCommandBuffer commands, const Tube& tube)
{
    const std::array<float, 6> shape{tube.widthMm, tube.heightMm, tube.thicknessMm, tube.index, tube.transmission, tube.phosphorAlbedo};
    if (kernel_.image() && shape == kernelShape_)
    {
        return;
    }
    kernelShape_ = shape;
    const auto kernel = halationKernel(tube, tube.widthMm / kHaloWidth, tube.heightMm / kHaloHeight, kHaloRadius);
    halationTotal_ = kernel.total;
    halationTruncated_ = kernel.truncated;
    const std::size_t bytes = kernel.value.size() * sizeof(float);
    kernelUpload_.create(gpu_, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(kernelUpload_.data(), kernel.value.data(), bytes);
    kernel_.create(gpu_, commands, kHaloRadius + 1, kHaloRadius + 1, VK_FORMAT_R32_SFLOAT);
    kernel_.copyFrom(commands, kernelUpload_.buffer());
}

void TubeRenderer::ensure(VkCommandBuffer commands, GpuImage& image, std::uint32_t width, std::uint32_t height)
{
    if (image.image() && image.width() == width && image.height() == height)
    {
        return;
    }
    // Cleared as it is made: the supply and trail images are read before they are first written.
    image.create(gpu_, commands, width, height, VK_FORMAT_R16G16B16A16_SFLOAT);
}

void TubeRenderer::pass(VkCommandBuffer commands, Stage stage, VkPipeline pipeline, VkImageView input, const GpuImage& output, VkImageView second, VkImageView third)
{
    passes_.bind(0, input);
    passes_.bind(1, second);
    passes_.bind(2, third);
    passes_.draw(commands, pipeline, output.view(), output.width(), output.height());
    if (timer_)
    {
        timer_->mark(commands, std::uint32_t(stage));
    }
}

void TubeRenderer::render(VkCommandBuffer commands, const TubeTargets& targets, const TubeInput& input, const Tube& tube, const Settings& settings)
{
    const std::uint32_t width = targets.width, height = targets.height;
    const FrameParams p = frameParams(input, tube, settings, {targets.pictureWidth, targets.pictureHeight, roomMean_}, width, height);
    // The signal-rate passes and bloom have values of their own to work out.
    const Signal signal = signalFor(settings.standard);
    const bool encoded = p.carrier[2] != float(Connection::Rgb);
    const std::uint32_t lineSamples = encoded ? signal.samplesPerLine : settings.signalWidth;
    const bool bloomed = p.tone[3] > 0;
    timer_ = targets.timer;

    passes_.constants(commands, &p);
    for (std::uint32_t slot = 0; slot < PassSet::kSlots; ++slot)
    {
        passes_.bind(slot, VK_NULL_HANDLE);
    }
    passes_.bind(3, panorama_.view());
    passes_.bind(6, targets.lettering);

    VkImageView last = targets.picture;
    VkImageView halo = VK_NULL_HANDLE;
    VkImageView current = VK_NULL_HANDLE;
    if (settings.enabled)
    {
        ensure(commands, signal_, settings.signalWidth, settings.signalHeight);
        ensure(commands, lines_, width, settings.signalHeight);
        pass(commands, Stage::Source, signalPass_, targets.picture, signal_);
        VkImageView video = signal_.view();
        if (encoded)
        {
            ensure(commands, wire_, lineSamples, settings.signalHeight);
            ensure(commands, decoded_, lineSamples, settings.signalHeight);
            // Those two passes read their line length from target.x and sizes.x.
            FrameParams stage = p;
            stage.target[0] = float(lineSamples);
            passes_.constants(commands, &stage);
            pass(commands, Stage::Encode, encodePass_, video, wire_);
            stage.sizes[0] = float(lineSamples);
            passes_.constants(commands, &stage);
            pass(commands, Stage::Decode, decodePass_, wire_.view(), decoded_);
            video = decoded_.view();
            passes_.constants(commands, &p);
        }
        pass(commands, Stage::Lines, linesPass_, video, lines_);
        last = lines_.view();

        if (settings.trails || settings.faintTail)
        {
            ensure(commands, trail_[0], lines_.width(), lines_.height());
            ensure(commands, trail_[1], lines_.width(), lines_.height());
            trailIndex_ ^= 1;
            pass(commands, Stage::Trails, trailPass_, last, trail_[trailIndex_], trail_[trailIndex_ ^ 1].view());
            last = trail_[trailIndex_].view();
        }
        ensure(commands, load_[0], 1, 1);
        ensure(commands, load_[1], 1, 1);
        loadIndex_ ^= 1;
        pass(commands, Stage::Supply, supplyPass_, last, load_[loadIndex_], load_[loadIndex_ ^ 1].view());
        current = load_[loadIndex_].view();
        if (settings.doming)
        {
            // Heat in the mask over a coarse grid; it takes a few seconds to come and go.
            ensure(commands, dome_[0], 32, 24);
            ensure(commands, dome_[1], 32, 24);
            domeIndex_ ^= 1;
            FrameParams stage = p;
            // The first frame starts warmed to what it shows, so that a still picture is settled.
            stage.wear[0] = domeFresh_ ? 1.0f : float(1.0 - std::exp(-input.seconds / 3.0));
            domeFresh_ = false;
            passes_.constants(commands, &stage);
            pass(commands, Stage::Doming, domePass_, last, dome_[domeIndex_], dome_[domeIndex_ ^ 1].view(), current);
            passes_.constants(commands, &p);
        }
        else
        {
            domeFresh_ = true;
        }
        if (settings.burnIn)
        {
            // Worn in steps of a second: each frame's share is too small for the buffer to hold.
            const bool made =
                !burn_[0].image() || burn_[0].width() != std::uint32_t(settings.signalWidth) || burn_[0].height() != std::uint32_t(settings.signalHeight);
            ensure(commands, burn_[0], settings.signalWidth, settings.signalHeight);
            ensure(commands, burn_[1], settings.signalWidth, settings.signalHeight);
            burnWaited_ = made ? 0.0 : burnWaited_ + input.seconds;
            if (burnWaited_ >= 1.0)
            {
                burnIndex_ ^= 1;
                FrameParams stage = p;
                // Minutes, where a real tube takes months.
                stage.wear[1] = float(1.0 - std::exp(-burnWaited_ / 90.0));
                burnWaited_ = 0;
                passes_.constants(commands, &stage);
                pass(commands, Stage::BurnIn, burnPass_, last, burn_[burnIndex_], burn_[burnIndex_ ^ 1].view());
                passes_.constants(commands, &p);
            }
        }
        if (settings.halation)
        {
            prepareGlass(commands, tube);
            ensure(commands, haloEmission_, kHaloWidth, kHaloHeight);
            ensure(commands, halo_, kHaloWidth, kHaloHeight);
            pass(commands, Stage::HaloLight, haloEmissionPass_, last, haloEmission_, VK_NULL_HANDLE, current);
            pass(commands, Stage::HaloSpread, haloPass_, haloEmission_.view(), halo_, kernel_.view());
            halo = halo_.view();
        }
    }
    passes_.bind(4, settings.doming ? dome_[domeIndex_].view() : VK_NULL_HANDLE);
    passes_.bind(5, settings.burnIn ? burn_[burnIndex_].view() : VK_NULL_HANDLE);
    if (bloomed)
    {
        ensure(commands, face_, width, height);
        ensure(commands, spread_[0], width, height);
        ensure(commands, spread_[1], width, height);
        pass(commands, Stage::Face, facePass_, last, face_, halo, current);
        pass(commands, Stage::BloomAcross, bloomAcrossPass_, face_.view(), spread_[0]);
        pass(commands, Stage::BloomDown, bloomDownPass_, spread_[0].view(), spread_[1]);
        passes_.bind(8, face_.view());
        passes_.bind(9, spread_[1].view());
    }
    passes_.bind(0, last);
    passes_.bind(1, halo);
    passes_.bind(2, current);
    passes_.draw(commands, targets.format == VK_FORMAT_B8G8R8A8_UNORM ? tubePass_ : linearTubePass_, targets.output, width, height);
    if (timer_)
    {
        timer_->mark(commands, std::uint32_t(Stage::Tube));
    }
    barrier(commands);
}

} // namespace crt
