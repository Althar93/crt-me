#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <istream>
#include <optional>
#include <string>
#include <vector>

namespace crt
{

// A Radiance .hdr picture in linear light, four floats a pixel.
struct HdrImage
{
    int width = 0, height = 0;
    std::vector<float> rgba;
    float meanLuminance = 0; // over the whole sphere, for an equirectangular panorama
};

// Reads the run-length coded RGBE form that panoramas are published in. Empty if it is not that.
inline std::optional<HdrImage> readHdr(std::istream& in)
{
    std::string line;
    if (!std::getline(in, line) || line.rfind("#?", 0) != 0)
    {
        return std::nullopt;
    }
    while (std::getline(in, line) && !line.empty())
    {
    }
    HdrImage image;
    if (!std::getline(in, line) || sscanf_s(line.c_str(), "-Y %d +X %d", &image.height, &image.width) != 2 || image.width < 8 || image.width > 8192 ||
        image.height < 1 || image.height > 4096)
    {
        return std::nullopt;
    }

    image.rgba.resize(size_t(image.width) * image.height * 4);
    std::vector<std::uint8_t> row(size_t(image.width) * 4); // all red, then green, blue, exponent
    double total = 0, weight = 0;
    for (int y = 0; y < image.height; ++y)
    {
        std::uint8_t start[4];
        if (!in.read(reinterpret_cast<char*>(start), 4) || start[0] != 2 || start[1] != 2 || ((start[2] << 8) | start[3]) != image.width)
        {
            return std::nullopt;
        }
        for (int channel = 0; channel < 4; ++channel)
        {
            std::uint8_t* out = row.data() + size_t(channel) * image.width;
            for (int x = 0; x < image.width;)
            {
                int count = in.get();
                const bool run = count > 128;
                if (run)
                {
                    count -= 128;
                }
                if (!in || count <= 0 || x + count > image.width)
                {
                    return std::nullopt;
                }
                if (run)
                {
                    std::memset(out + x, in.get(), size_t(count));
                }
                else
                {
                    in.read(reinterpret_cast<char*>(out + x), count);
                }
                x += count;
            }
        }
        const double solidAngle = std::sin(3.14159265358979 * (y + 0.5) / image.height);
        for (int x = 0; x < image.width; ++x)
        {
            const int exponent = row[size_t(3) * image.width + x];
            const float scale = exponent ? std::ldexp(1.0f, exponent - 136) : 0.0f;
            float* pixel = &image.rgba[(size_t(y) * image.width + x) * 4];
            for (int c = 0; c < 3; ++c)
            {
                pixel[c] = row[size_t(c) * image.width + x] * scale;
            }
            pixel[3] = 1;
            total += solidAngle * (0.2126 * pixel[0] + 0.7152 * pixel[1] + 0.0722 * pixel[2]);
            weight += solidAngle;
        }
    }
    if (!in || total <= 0)
    {
        return std::nullopt;
    }
    image.meanLuminance = float(total / weight);
    return image;
}

} // namespace crt
