// The About card: the version and shortcuts as a picture, to be shown through the tube.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace crt
{

// BGRA, width x height, in an 8x8 dot font.
std::vector<std::uint8_t> drawAboutCard(int width, int height, const std::wstring& lockHotkey, const std::wstring& screenshotHotkey);

// A line or two of on-screen display near the bottom of an otherwise clear picture, as a set
// shows when a setting changes. BGRA; alpha is zero where the picture shows through.
// corner holds further lines, set at the bottom right.
std::vector<std::uint8_t> drawCaption(int width, int height, const std::wstring& text, const std::wstring& corner = {});

// One line naming a button, in yellow on a dark plate that fills the picture: BGRA,
// labelWidth(text) x kLabelHeight.
constexpr int kLabelHeight = 12;
int labelWidth(const std::wstring& text);
std::vector<std::uint8_t> drawLabel(const std::wstring& text);

} // namespace crt
