#pragma once

#include "state.hpp"
#include "eight_spells.hpp"
#include "chrysalis_spells.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace vanacore::soulspire {

// Menu colouring and cast confirmation both read the live 100-byte magic
// resource, independently of the spell-list visibility callback.
using MagicRow = std::array<std::uint8_t, 100>;
using MagicOriginals = std::unordered_map<std::uint16_t, MagicRow>;

// Dynamic books own their aliases, including a negative eligibility result.
// Classic aliases require the same synchronized carrier and magic type as
// the visible menu. Zero delegates to the ordinary game name lookup.
inline int resolve_menu_spell_name(EngineState& state, std::string_view name, int magic_type,
                                    bool check_eligibility, const std::uint8_t* classic_table)
{
    if (const int id = state.resolve_dynamic_spell_name(name, magic_type); id != 0) {
        if (check_eligibility)
            state.increment_hook_hit("missing_spell_bit");
        return id;
    }
    if (!classic_table)
        return 0;
    const int id = state.resolve_classic_spell_name(name);
    if (id <= 0)
        return 0;
    const auto* row = classic_table + static_cast<std::size_t>(id) * MagicRow{}.size();
    const auto type = row[2] | (row[3] << 8);
    return (row[0] | (row[1] << 8)) == id && (!magic_type || type == magic_type) ? id : 0;
}

inline void prepare_whm_spell(MagicRow& row, const VisibilityRecord& rule, unsigned level, bool matins,
                              const auto& cost, const auto& timing)
{
    const unsigned id = rule.action_id;
    if (rule.branch == 1 && (id == 109 || id == 113)) {
        if (matins && level >= 50) {
            cost(0);
            timing(0, 18);
        } else {
            timing(4, 18);
        }
    } else if (rule.branch == 2) {
        cost(0);
        if (id == 28) timing(8, 6);
        if (id == 29) timing(10, 8);
        if (id == 30) timing(12, 12);
        if (id == 21) timing(14, 14);
    } else if (rule.branch == 3) {
        row[12] = 6;
        if (id == 109 || id == 114 || id == 115 || id == 118)
            cost(0);
    }
}

inline void prepare_nin_spell(MagicRow& row, const VisibilityRecord& rule,
                              const auto& timing)
{
    const unsigned id = rule.action_id;
    if (rule.branch == 1 && id >= 320 && id <= 335 && (id - 320) % 3 == 0) {
        constexpr unsigned seconds[] = {12,16,14,18,22,45};
        timing(id == 335 ? 4 : 2, seconds[(id - 320) / 3]);
    }
    if (rule.branch == 1 && id == 338) timing(6, 20);
    if (rule.branch == 1 && id == 339) timing(5, 30);
    if (rule.branch == 2 && (id == 338 || id == 339)) row[12] = id == 338 ? 6 : 5;
    if (rule.branch == 3 && (id == 341 || id == 344)) timing(2, 0);
    if (rule.branch == 3 && id == 320) timing(4, 10);
}

inline void prepare_blu_spell(MagicRow& row, const VisibilityRecord& rule, unsigned level, unsigned retail_level, bool surge,
                              const auto& cost, const auto& timing)
{
    const unsigned id = rule.action_id;
    if (rule.branch == 1) {
        struct Spell { unsigned id, mp, quarters, seconds; };
        constexpr Spell spells[] = {
            {597,6,2,7}, {551,5,2,7}, {577,5,2,7}, {529,16,2,12},
            {527,24,2,13}, {569,28,2,16}, {543,25,2,17}, {626,26,6,16},
            {554,32,2,20}, {591,36,7,20}, {644,30,6,18},
        };
        for (const auto& spell : spells) {
            if (spell.id == id) {
                cost(spell.mp);
                timing(spell.quarters, spell.seconds);
                if (id == 626 || id == 591) {
                    row[70] = row[71] = 0;
                    row[72] = 0x0D;
                }
                break;
            }
        }
    } else if (rule.branch == 3) {
        for (const auto& spell : chrysalis::catalog) {
            if (id != spell.id || rule.min_effective_level != spell.level || level < spell.level)
                continue;
            cost(surge ? 0 : spell.mp);
            // Recast hints are a byte of quarter-seconds. The server sends
            // Last Instar's full 90-second timer with the completed cast.
            row[12] = surge ? 0 : spell.cast_quarters;
            row[13] = static_cast<std::uint8_t>(std::min(255u, 4u * spell.recast_seconds));
            if (id >= 658) {
                row[68] = 0;
                row[70] = row[71] = 0;
                if (id == 690) row[72] = 1; // Last Instar replaces an area heal.
            }
            break;
        }
    } else if (rule.branch == 2 && level < retail_level && retail_level <= 99) {
        // Early Magus baseline spells use the original unlock and MP.
        const unsigned mp = row[10] | (row[11] << 8);
        const auto ratio = std::max(0.2, static_cast<double>(level) / retail_level);
        cost(std::min(mp, std::max(4u, static_cast<unsigned>(mp * ratio + 0.5))));
    }
}

inline void prepare_soul_spell(MagicRow& row, const VisibilityRecord& rule, unsigned level, bool free_cast = false)
{
    const unsigned id = rule.action_id;
    const auto cost = [&](unsigned mp) {
        row[10] = static_cast<std::uint8_t>(mp);
        row[11] = static_cast<std::uint8_t>(mp >> 8);
    };
    const auto timing = [&](unsigned quarters, unsigned seconds) {
        row[12] = static_cast<std::uint8_t>(quarters);
        row[13] = static_cast<std::uint8_t>(seconds * 4);
    };
    const auto offset = 14 + 2 * rule.job;
    const unsigned retail_level = row[offset] | (row[offset + 1] << 8);
    const std::uint16_t unlock = rule.min_effective_level;
    std::memcpy(row.data() + offset, &unlock, sizeof(unlock));
    // Only the registered, unlocked job and branch may repurpose these
    // classic carriers. Other rows retain their existing targeting policy.
    const auto* spell = eight_spells::find(rule.job, rule.branch, id);
    if (spell && level >= spell->level && rule.min_effective_level == spell->level) {
        cost(eight_spells::mp_cost(*spell, level));
        row[12] = spell->cast_quarters;
        // One byte holds 63.75 seconds. The server sends the actual cooldown
        // in the cast result. Saturate the menu hint instead of wrapping it.
        row[13] = static_cast<std::uint8_t>(std::min(255u, 4 * eight_spells::recast_seconds(*spell, level)));
        row[6] = spell->mask;
        row[7] = 0;
        row[68] = 0;
        row[69] = spell->mask == 1 ? 0 : 12;
        row[70] = row[71] = 0;
        row[72] = spell->mask == 1 ? 1 : spell->mask == 0x20 ? 0x0D : 0;
        return;
    }
    // Only explicit Soul spells replace donor Arts/Addendum prerequisites.
    if (rule.job == 3 || rule.job == 5 || rule.job == 8 || rule.job == 20)
        row[68] = 0;
    switch (rule.job) {
    case 3: // WHM. Percentage costs are validated and charged by the server.
        prepare_whm_spell(row, rule, level, free_cast, cost, timing);
        break;
    case 8: // DRK
        if (rule.branch == 1) { cost(12); timing(6, 12); }
        if (rule.branch == 2 && id == 277) { cost(0); timing(0, 45); }
        if (rule.branch == 2 && id == 246) { cost(12); timing(row[12], 30); }
        if (rule.branch == 3) { cost(10); timing(4, 12); }
        break;
    case 13: // NIN. Times in the client resource are in quarters of a second.
        prepare_nin_spell(row, rule, timing);
        break;
    case 15: // SMN
        if (rule.branch == 1 || rule.branch == 3) {
            cost(5);
            timing(6, 5);
        }
        break;
    case 16: // BLU
        prepare_blu_spell(row, rule, level, retail_level, free_cast, cost, timing);
        break;
    case 20: // SCH
        if (rule.branch == 3 && (id == 99 || id == 159)) {
            cost(id == 99 ? 0 : 4);
            timing(2, id == 99 ? 0 : 6);
        }
        break;
    case 21: // GEO
        if (rule.branch == 1) {
            cost(id == 783 ? 0 : 4);
            timing(id == 783 ? 3 : 2, id == 783 ? 18 : 5);
        } else if (rule.branch == 3) {
            cost(id == 159 ? 3 : 0);
            timing(id == 159 ? 2 : 3, id == 159 ? 4 : 0);
        }
        break;
    case 22: // RUN Conduction stacks can reduce the actual server charge.
        if (rule.branch == 1 && (id == 363 || id == 364)) {
            // Never block a cast payable with three stacks. The server
            // prices the actual stack count and rejects insufficient MP.
            const auto lv = std::clamp(level, 10u, 75u);
            const auto base = id == 364 ? 32 + (8 * (std::max(55u,lv) - 55) + 10) / 20
                                        : 8 + (16 * (std::max(15u,lv) - 15) + 30) / 60;
            cost((base * 55 + (id == 363 ? 50 : 0)) / 100);
        }
        break;
    }
}

// Inherited spells still require the learned bit and any Arts, Blue Magic
// set or other prerequisites. Only lower the active main job's level field.
// The hook restores these rows on every Soul, job or level change.
inline void apply_inherited_milestones(std::uint8_t* table, MagicOriginals& originals,
                                       const ActiveSoul& soul)
{
    if (!table || !soul.known || soul.job < 1 || soul.job > 22 || soul.branch < 1 ||
        soul.branch > 3 || soul.effective_level < 10 || soul.effective_level >= 75)
        return;
    const auto offset = 14 + 2 * soul.job;
    for (std::uint16_t id = 1; id < kTrustSpellBaseId; ++id) {
        auto* entry = table + id * MagicRow{}.size();
        if ((entry[0] | (entry[1] << 8)) != id || originals.count(id))
            continue;
        const unsigned required = entry[offset] | (entry[offset + 1] << 8);
        if (required > soul.effective_level && kit_unlock(required) <= soul.effective_level) {
            MagicRow saved{};
            std::memcpy(saved.data(), entry, saved.size());
            originals.emplace(id, saved);
            entry[offset] = static_cast<std::uint8_t>(kit_unlock(required));
        }
    }
}

inline void apply_soul_spells(std::uint8_t* table, MagicOriginals& originals,
                              const std::vector<VisibilityRecord>& rules, unsigned level, bool free_cast = false)
{
    for (const auto& rule : rules) {
        if (!table || rule.job == 0 || rule.job > 22 || !rule.action_id || rule.action_id >= 896 ||
            rule.kind != ActionKind::Spell || rule.action != VisibilityRuleAction::Show ||
            level < rule.min_effective_level)
            continue;
        auto* entry = table + rule.action_id * MagicRow{}.size();
        MagicRow row{};
        std::memcpy(row.data(), entry, row.size());
        if ((row[0] | (row[1] << 8)) != rule.action_id)
            continue;
        if (!originals.emplace(rule.action_id, row).second)
            continue;
        prepare_soul_spell(row, rule, level, free_cast);
        std::memcpy(entry, row.data(), row.size());
    }
}
} // namespace vanacore::soulspire
