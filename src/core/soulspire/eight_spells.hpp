#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace vanacore::soulspire::eight_spells {

// These rows belong to a specific job and Soul. A donor ID such as Cure or
// Sandstorm can carry unrelated actions on a different Soul or a normal job.
struct Spell {
    std::uint8_t job{};
    std::uint8_t branch{};
    std::uint16_t id{};
    std::uint8_t level{};
    std::uint8_t mask{};
    std::uint16_t mp{};
    std::uint8_t cast_quarters{};
    std::uint16_t recast_seconds{};
    std::string_view title{};
};

inline constexpr Spell catalog[] = {
#include "eight_spells.inc"
};

inline constexpr const Spell* find(unsigned job, unsigned branch, unsigned id) noexcept
{
    if (job != 5 && job != 7) return nullptr;
    for (const auto& spell : catalog)
        if (spell.job == job && spell.branch == branch && spell.id == id)
            return &spell;
    return nullptr;
}

inline constexpr unsigned rank(unsigned level) noexcept
{
    return level >= 75 ? 7 : std::max(1u, level / 10) - 1;
}

inline constexpr unsigned mp_cost(const Spell& spell, unsigned level) noexcept
{
    unsigned mp = spell.mp;
    // Zero for percentage-priced Lightkeeper actions leaves the live max MP
    // and light-stack checks with the server. Retail cannot price these rows.
    if (spell.job != 5) return mp;
    if (spell.branch == 3) {
        if (level < 20 || !mp) return mp;
        return std::min(mp - 1, (mp * (level >= 75 ? 85 : 90) + 99) / 100);
    }
    if (spell.branch != 2) return mp;

    // Arbiter's efficiency applies to enhancements and time spells only.
    switch (spell.id) {
    case 1: case 2: case 3: case 4: case 23: case 143: case 216:
    case 253: case 258: case 259: case 260: return mp;
    case 99: case 107: {
        constexpr unsigned costs[] = {20, 24, 28, 32, 36, 40, 45, 50};
        mp = costs[rank(level)];
        if (spell.id == 99) mp = std::min(45u, mp);
        break;
    }
    }
    const unsigned percent = level >= 75 ? 80 : level >= 50 ? 85 : level >= 30 ? 90 : 100;
    return (mp * percent + 99) / 100;
}

inline constexpr unsigned recast_seconds(const Spell& spell, unsigned level) noexcept
{
    if (spell.job == 5 && spell.branch == 2) {
        if (spell.id == 107) return 0; // Temporal Stasis starts on the triggering hit.
        if (spell.id == 99) {
            constexpr unsigned seconds[] = {90, 85, 80, 75, 70, 65, 60, 60};
            return seconds[rank(level)];
        }
    }
    return spell.recast_seconds;
}

} // namespace vanacore::soulspire::eight_spells
