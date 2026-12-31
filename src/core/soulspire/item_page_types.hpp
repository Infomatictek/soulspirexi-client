#pragma once

#include <cstdint>

namespace vanacore::soulspire::item_pages {

// Only public display data. No player state, equipment eligibility or stat calculation.
struct Page {
    std::uint16_t item = 0;
    const char* soul = "";
    unsigned level = 0;
    const char* slot = "";
    const char* text = "";
    int damage = -1;
};

struct Selection {
    std::uint16_t item = 0;
    std::uint8_t bag = 0, index = 0;
    bool operator==(const Selection&) const = default;
};

} // namespace vanacore::soulspire::item_pages
