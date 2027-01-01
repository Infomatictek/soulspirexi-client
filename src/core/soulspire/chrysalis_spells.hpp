#pragma once

#include <cstdint>
#include <string_view>

namespace vanacore::soulspire::chrysalis {

// Server patch 0187. Keep the effective Head Butt cost after its discount.
struct Spell {
    std::uint16_t id;
    std::uint8_t level, mp, cast_quarters, recast_seconds;
    std::string_view name;
};

inline constexpr Spell catalog[] = {
    { 682, 10,  6, 2, 15, "Rattle Fang" },
    { 623, 10,  8, 2, 10, "Head Butt" },
    { 547, 10, 10, 3, 45, "Cocoon" },
    { 517, 10, 10, 2, 20, "Metallic Body" },
    { 697, 20, 14, 2, 12, "Scissor Maw" },
    { 661, 30, 16, 2, 25, "Shed Skin" },
    { 658, 40, 28, 3, 20, "Broodshell" },
    { 593, 50, 36, 4,  6, "Magic Fruit" },
    { 632, 60, 48, 6, 35, "Diamondhide" },
    { 647, 60, 24, 4, 45, "Zephyr Mantle" },
    { 662, 70, 18, 2, 45, "Siphon Gills" },
    { 614, 70, 32, 4, 45, "Saline Coat" },
    { 690, 75, 36, 3, 90, "Last Instar" },
};

} // namespace vanacore::soulspire::chrysalis
