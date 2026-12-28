//! The About card: the version and shortcuts as a picture, to be shown through the tube.
#ifndef CRTME_PLATFORM_WINDOWS_ABOUT_H
#define CRTME_PLATFORM_WINDOWS_ABOUT_H
#include <cstdint>
#include <string>
#include <vector>

#include "renderer/tube_renderer.h"

namespace crt
{

    //! BGRA, width x height, in an 8x8 dot font.
    std::vector<std::uint8_t> drawAboutCard( int width, int height, const std::wstring& lockHotkey, const std::wstring& screenshotHotkey );

    //! A line or two of on-screen display near the bottom of an otherwise clear picture, as a set
    //! shows when a setting changes. BGRA; alpha is zero where the picture shows through.
    std::vector<std::uint8_t> drawCaption( int width, int height, const std::wstring& text );

    //! The caption is stretched over the whole picture, so its bitmap is as much wider than a card as
    //! the picture is wider than 4:3, which keeps the letters' shape.
    int captionWidth( int cardWidth, double pictureAspect );

    //! One line naming a button, in yellow on a dark plate that fills the picture: BGRA,
    //! labelWidth(text) x kLabelHeight.
    constexpr int             kLabelHeight = 12;
    int                       labelWidth( const std::wstring& text );
    std::vector<std::uint8_t> drawLabel( const std::wstring& text );

    //! The stretches of the program's own work between a frame being captured and its being presented,
    //! in the order they run.
    enum class CpuStage
    {
        Capture, //!< taking the frame from Windows and copying it
        Setup,   //!< working out what to draw
        Wait,    //!< held until the graphics card has finished the frame before
        Record,
        Submit,
        Present,
    };
    constexpr std::size_t kCpuStages = std::size_t( CpuStage::Present ) + 1;
    using CpuTimes                   = std::array<double, kCpuStages>; //!< milliseconds

    //! The benchmark's panel, in up to three parts: the lines of figures, the CPU's cost and the GPU's.
    //! A cost is one bar divided among the stages that ran, and under it what each is and costs, the
    //! dearest first; with no stage it is left out.
    //! BGRA, kChartWidth x height; alpha is zero between the parts.
    constexpr int             kChartWidth = 180;
    std::vector<std::uint8_t> drawChart( const CpuTimes& cpu, const StageTimes& gpu, const std::wstring& figures, int& height );

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_ABOUT_H
