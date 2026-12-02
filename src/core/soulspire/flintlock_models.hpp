#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace flintlock {

inline constexpr std::array<std::uint16_t, 27> gun_models{
    0, 57, 58, 59, 60, 63, 83, 85, 90, 92, 93, 94, 95, 97, 99, 103, 107,
    109, 120, 123, 127, 134, 139, 143, 149, 152, 155
};
inline constexpr std::array<std::uint32_t, 7> ranged_bases{9416, 12592, 15768, 18944, 22120, 25520, 28696};
inline constexpr std::uint32_t first_pair = 256;
inline constexpr std::uint32_t pair_count = gun_models.size() * gun_models.size();
inline constexpr std::uint32_t first_file = 500000;

struct ModelGroup {
    std::uint32_t base;
    std::uint32_t count;
};
using ModelGroups = std::array<ModelGroup, 6>;
static_assert(sizeof(ModelGroups) == 48);

// The game adds the look ID to group zero's file base. These immutable rows
// use the same six-group layout as its ordinary per-race equipment tables.
struct PairTables {
    std::array<ModelGroups, ranged_bases.size()> installed{};
    std::array<std::array<ModelGroups, pair_count>, ranged_bases.size()> fallback{};

    constexpr PairTables()
    {
        for (std::size_t race = 0; race < ranged_bases.size(); ++race) {
            installed[race][0] = {first_file + static_cast<std::uint32_t>(race)*pair_count - first_pair,
                                  first_pair + pair_count};
            for (std::uint32_t pair = 0; pair < pair_count; ++pair) {
                const auto main = gun_models[pair / gun_models.size()];
                const auto sub = gun_models[pair % gun_models.size()];
                fallback[race][pair][0] = {ranged_bases[race] + (main ? main : sub) - first_pair - pair,
                                           first_pair + pair_count};
            }
        }
    }

    const ModelGroups* select(std::uint32_t retail_base, std::uint32_t model, bool assets) const noexcept
    {
        if (model < first_pair || model >= first_pair + pair_count)
            return nullptr;
        for (std::size_t race = 0; race < ranged_bases.size(); ++race) {
            if (ranged_bases[race] == retail_base)
                return assets ? &installed[race] : &fallback[race][model-first_pair];
        }
        return nullptr;
    }
};

} // namespace flintlock
