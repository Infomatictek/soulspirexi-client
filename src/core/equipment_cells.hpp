#pragma once

#include "soulspire/state.hpp"

#include <cstdio>
#include <vector>

namespace vanacore::equipstats {

// One stat to show: its label, its short one (none: empty) and its number as written
struct Cell {
    const char* label;
    const char* brief;
    char value[16];
};

inline void add_spellfletcher_cells(std::vector<Cell>& totals, const soulspire::EngineState& engine = soulspire::engine())
{
    const auto soul = engine.active_soul();
    if (engine.enabled() && soul.known &&
        soulspire::ranged_slots::is_spellfletcher(soul.job, soul.branch, soul.effective_level)) {
        const auto loadout = engine.ranged_equipment();
        Cell scroll{loadout.scroll_support ? "Support scroll" : "Bound scroll", "Scroll", {}};
        if (loadout.scroll_bound)
            std::snprintf(scroll.value, sizeof scroll.value, "%s #%u",
                          loadout.scroll_support ? loadout.scroll_name : loadout.scroll_element,
                          static_cast<unsigned>(loadout.ranged.inv_slot));
        else
            std::snprintf(scroll.value, sizeof scroll.value, "None");
        totals.push_back(scroll);
        if (loadout.scroll_support) {
            Cell element{"Scroll element", "Element", {}};
            std::snprintf(element.value, sizeof element.value, "%s", loadout.scroll_element);
            totals.push_back(element);
        }
        Cell focus{"Focus", "", {}};
        const auto id = loadout.sub.item_id;
        const char* name = id == soulspire::ranged_slots::kFocusTuningFork ? "Tuning Fork" :
                           id == soulspire::ranged_slots::kFocusLens ? "Lens" :
                           id == soulspire::ranged_slots::kFocusSeal ? "Seal" : "None";
        std::snprintf(focus.value, sizeof focus.value, "%s", name);
        totals.push_back(focus);
    }
}

} // namespace vanacore::equipstats
