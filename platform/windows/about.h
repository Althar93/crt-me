// The About card: the version and shortcuts as a picture, to be shown through the tube.
#pragma once
#include <cstdint>
#include <vector>

// BGRA, width x height, in an 8x8 dot font.
std::vector<std::uint8_t> drawAboutCard(int width, int height);
