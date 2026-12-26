#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace crt
{

struct Image
{
    UINT width = 0, height = 0;
    std::vector<std::uint8_t> bgra;
};

// COM must be initialised. Both throw winrt::hresult_error on failure.
Image loadImage(const std::wstring& path);
void saveImage(const std::wstring& path, const Image& image); // PNG

} // namespace crt
