#pragma once
#include <array>
#include <cstdint>

namespace kys::map_effects
{
// The classic .col file is a sequence of six-bit RGB triples, indexed by a byte.
struct DosColor
{
    static constexpr int maxChannel = 63;
    static constexpr int scale = 4;

    uint8_t r, g, b;
    bool operator==(const DosColor&) const = default;
};

inline constexpr int paletteColorCount = 256;
using DosPalette = std::array<DosColor, paletteColorCount>;
static_assert(sizeof(DosPalette) == 768);
}
