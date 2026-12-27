#pragma once
// The tube on the GPU: a picture that is already an image goes in, and the set showing it is drawn
// into another. Nothing here knows of windows, capture or files.
#include <array>

#include "core/frame_params.h"
#include "core/hdr_image.h"
#include "renderer/gpu.h"

namespace crt
{

// The stretches of a frame that can be timed apart, in the order they run.
enum class Stage
{
    Source,
    Encode,
    Decode,
    Lines,
    Trails,
    Supply,
    Doming,
    BurnIn,
    HaloLight,
    HaloSpread,
    Face,
    BloomAcross,
    BloomDown,
    Tube,
    Overlay, // whatever the host draws over the tube
};
constexpr std::size_t kStages = std::size_t(Stage::Overlay) + 1;

// Mean GPU milliseconds a frame of each stage. A stage that did not run is zero.
struct StageTimes
{
    std::array<double, kStages> ms{};
    int frames = 0; // how many the means are of
};

// Where one frame comes from and goes to. The images are in the general layout.
struct TubeTargets
{
    VkImageView picture = VK_NULL_HANDLE; // the source
    float pictureWidth = 0, pictureHeight = 0;
    VkImageView lettering = VK_NULL_HANDLE; // the set's on-screen display, laid over the signal; may be null
    VkImageView output = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_B8G8R8A8_UNORM; // of the output: that, or four floats for linear light
    std::uint32_t width = 0, height = 0;        // of the output
    GpuTimer* timer = nullptr;                  // if each stage is to be timed; it has been started
};

// One screen: it keeps what lasts from frame to frame (trails, supply, heat, burn-in).
class TubeRenderer
{
  public:
    // commands receives the first uploads; it must have run before render() is next recorded.
    void create(const Gpu& gpu, VkCommandBuffer commands, const ShaderLoader& shader, const HdrImage& room);
    // Records one frame. The frame recorded before must have finished on the GPU.
    void render(VkCommandBuffer commands, const TubeTargets& targets, const TubeInput& input, const Tube& tube, const Settings& settings);

    double halationTotal() const
    {
        return halationTotal_;
    }
    double halationTruncated() const
    {
        return halationTruncated_;
    }

  private:
    void ensure(VkCommandBuffer commands, GpuImage& image, std::uint32_t width, std::uint32_t height);
    void pass(VkCommandBuffer commands, Stage stage, VkPipeline pipeline, VkImageView input, const GpuImage& output, VkImageView second = VK_NULL_HANDLE,
              VkImageView third = VK_NULL_HANDLE);
    void prepareGlass(VkCommandBuffer commands, const Tube& tube);

    Gpu gpu_;
    GpuTimer* timer_ = nullptr; // of the frame being recorded
    PassSet passes_;
    VkPipeline signalPass_{}, linesPass_{}, encodePass_{}, decodePass_{}, supplyPass_{}, trailPass_{}, domePass_{}, burnPass_{};
    VkPipeline haloEmissionPass_{}, haloPass_{}, facePass_{}, bloomAcrossPass_{}, bloomDownPass_{};
    VkPipeline tubePass_{}, linearTubePass_{}; // to the screen's kind of image, and to floats

    GpuImage signal_, wire_, decoded_, lines_, haloEmission_, halo_;
    GpuImage load_[2], trail_[2], dome_[2], burn_[2];
    GpuImage face_, spread_[2]; // for bloom
    int domeIndex_ = 0, burnIndex_ = 0;
    bool domeFresh_ = true;
    double burnWaited_ = 0; // seconds of light not yet counted
    int loadIndex_ = 0, trailIndex_ = 0;

    GpuImage kernel_, panorama_;
    GpuBuffer kernelUpload_, panoramaUpload_;
    std::array<float, 6> kernelShape_{}; // what the kernel was worked out for
    float roomMean_ = 1;
    double halationTotal_ = 0, halationTruncated_ = 0;
};

} // namespace crt
