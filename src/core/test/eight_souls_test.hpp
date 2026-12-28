#pragma once

#include "../soulspire/eight_spells.hpp"
#include "../soulspire/ranged_slots.hpp"
#include "../soulspire/spell_menu.hpp"

#include <array>
#include <cstring>
#include <vector>

inline void check_eight_souls()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::ranged_slots;
    EngineState st;
    st.set_enabled(true);

    // All spell assignments use the actual menu unlock and resource path,
    // including the carriers reused by more than one Soul.
    std::vector<ActionRecord> actions;
    std::vector<VisibilityRecord> rules;
    for (const auto& sp : eight_spells::catalog) {
        ActionRecord action{};
        action.job = sp.job;
        action.branch = sp.branch;
        action.action_id = sp.id;
        action.name = sp.title;
        actions.push_back(action);
        rules.push_back({sp.job, sp.branch, ActionKind::Spell, sp.id, sp.level, VisibilityRuleAction::Show});
    }
    check(st.replace_actions(actions) == 82 && st.replace_visibility(rules) == 82,
          "Eight Souls registers 82 distinct classic spell carriers");
    std::vector<std::uint8_t> table(512 * MagicRow{}.size(), 0);
    for (unsigned id = 1; id < 512; ++id) {
        auto* entry = table.data() + id * MagicRow{}.size();
        entry[0] = static_cast<std::uint8_t>(id);
        entry[1] = static_cast<std::uint8_t>(id >> 8);
        entry[2] = 2;
        entry[6] = 91;
        entry[68] = 7;
        entry[71] = 9;
        entry[74] = 31;
    }
    const auto original = table;
    for (const auto& sp : eight_spells::catalog) {
        st.set_active_soul(1, sp.job, sp.branch, sp.level, true, "scope", 1);
        unsigned level = 0;
        const auto unlocked = st.spell_menu_unlocks(level);
        MagicOriginals saved;
        apply_soul_spells(table.data(), saved, unlocked, level);
        const auto* entry = table.data() + sp.id * MagicRow{}.size();
        check(saved.count(sp.id) == 1 && saved.at(sp.id)[6] == 91,
              "First write saves the exact native carrier for Soul change");
        check(entry[6] == sp.mask && entry[7] == 0 && entry[68] == 0 && entry[71] == 0 &&
              entry[69] == (sp.mask == 1 ? 0 : 12) &&
              entry[72] == (sp.mask == 1 ? 1 : sp.mask == 32 ? 13 : 0),
              "Native target, range and cursor follow the active Soul");
        check(entry[2] == 2 && entry[74] == 31 && entry[14 + 2 * sp.job] == sp.level &&
              entry[14 + 2 * 4] == 0, "Donor type, unrelated bytes and other jobs remain unchanged");
        check(entry[12] == sp.cast_quarters &&
              entry[13] == std::min(255u, 4 * eight_spells::recast_seconds(sp, level)),
              "Classic cast and recast use quarter-second fields");
        check(resolve_menu_spell_name(st, sp.title, 2, true, table.data()) == sp.id &&
              resolve_menu_spell_name(st, sp.title, 0, false, table.data()) == sp.id,
              "Active aliases resolve with a matching or unspecified magic type");
        check(resolve_menu_spell_name(st, sp.title, 1, true, table.data()) == 0 &&
              resolve_menu_spell_name(st, sp.title, 2, true, nullptr) == 0,
              "A mismatched type or missing synchronized table leaves lookup to the game");
        auto& low_id = table[sp.id * MagicRow{}.size()];
        low_id ^= 1;
        check(resolve_menu_spell_name(st, sp.title, 2, true, table.data()) == 0,
              "Stale carrier IDs cannot claim a classic alias");
        low_id ^= 1;
        const auto applied = table;
        apply_soul_spells(table.data(), saved, unlocked, level);
        check(applied == table, "Reapplying a menu does not compound changes");
        for (const auto& [id, row] : saved)
            std::memcpy(table.data() + id * row.size(), row.data(), row.size());
        check(table == original, "Switching Souls can restore every byte of the previous resource");
        st.update_live_job_level(sp.job, sp.level - 1);
        check(st.resolve_classic_spell_name(sp.title) == 0, "Level sync removes the command alias");
    }
    const auto verify = [&](unsigned job, unsigned branch, unsigned level, unsigned id,
                            unsigned mp, unsigned cast, unsigned recast) {
        st.set_active_soul(1, static_cast<std::uint8_t>(job), static_cast<std::uint8_t>(branch),
                           static_cast<std::uint8_t>(level), true, "scope", 2);
        unsigned current = 0;
        const auto rows = st.spell_menu_unlocks(current);
        auto local = original;
        MagicOriginals saved;
        apply_soul_spells(local.data(), saved, rows, current);
        const auto* entry = local.data() + id * MagicRow{}.size();
        check((unsigned{entry[10]} | (unsigned{entry[11]} << 8)) == mp && entry[12] == cast && entry[13] == recast,
              "Scoped classic cost and timing match level and stay representable");
    };
    verify(5, 3, 10, 144, 6, 6, 12);
    verify(5, 3, 20, 144, 5, 6, 12);
    verify(5, 3, 75, 165, 17, 10, 28);
    verify(5, 2, 10, 99, 20, 4, 255);
    verify(5, 2, 75, 99, 36, 4, 240);
    verify(5, 2, 75, 107, 40, 4, 0);
    verify(5, 2, 75, 97, 80, 8, 255);
    verify(5, 2, 75, 4, 88, 10, 32);
    verify(7, 1, 75, 4, 0, 2, 120);
    verify(7, 3, 75, 97, 0, 8, 240);
    check(st.resolve_classic_spell_name("Divine COMMUNION") == 97 &&
          st.resolve_classic_spell_name("Grand Verdict") == 0, "Shared donor 97 follows the active job");
    st.set_active_soul(1, 5, 2, 75, true, "scope", 3);
    check(st.resolve_classic_spell_name("borrowed TIME") == 99, "Arbiter accepts the displayed spell name");
    st.clear_visibility();
    check(st.resolve_classic_spell_name("Borrowed Time") == 0, "Missing visibility never grants spell aliases");
    st.replace_visibility(rules);
    st.clear_active_soul("zone");
    check(st.resolve_classic_spell_name("Borrowed Time") == 0, "Zone clear drops aliases");
    check(st.dynamic_spell_count() == 0, "Classic carriers are not global dynamic slots");

    // The server permits six status bolts in Sub and a starter Light Crossbow.
    st.set_active_soul(1, 6, 3, 10, true, "equipment", 4);
    for (std::uint16_t bolt = 18148; bolt <= 18153; ++bolt) {
        check(st.allows_equipment_slot(1, bolt) && !st.allows_equipment_slot(3, bolt) &&
              allows_sub_weapon_equip(6, 3, 10, bolt), "Phantom coating only belongs in Sub");
        check(remapped_source_slot(6, 3, 10, bolt, 1) == 3 &&
              classify_menu_candidate(6, 3, 10, bolt, 2, true) == MenuFilterAction::AllowDirect,
              "Phantom picker remaps a native Ammo bolt to Sub");
        check(plan_can_equip(6, 3, 10, bolt, 1, true, true, 8).decision == CanEquipDecision::Allow &&
              plan_can_equip(6, 3, 10, bolt, 1, true, true, 2).decision == CanEquipDecision::Deny &&
              plan_can_equip(6, 3, 10, bolt, 1, true, false, 8).decision == CanEquipDecision::Deny,
              "Phantom validates the native equipment slot mask");
        check(allows_main_with_sub_equip(6, 3, 10, 16448, bolt, 2) &&
              !allows_main_with_sub_equip(6, 3, 10, 16535, bolt, 3), "Coating permits a dagger main only");
        check(!allows_sub_weapon_equip(6, 3, 9, bolt) && !allows_sub_weapon_equip(6, 2, 10, bolt) &&
              !allows_sub_weapon_equip(5, 3, 10, bolt), "Other jobs, branches and synced levels keep retail rules");
    }
    check(plan_can_equip(6, 3, 10, 17216, 2, true, true, 4).decision == CanEquipDecision::Allow &&
          plan_can_equip(6, 3, 10, 17216, 2, true, true, 8).decision == CanEquipDecision::Deny,
          "Starter Light Crossbow requires a native Ranged slot");
    check(!allows_sub_weapon_equip(6, 3, 10, 17336) && st.allows_equipment_slot(3, 17336),
          "Normal damage bolts remain Ammo");
    unsigned level = 25;
    std::uint32_t jobs = 1u << 11;
    check(adjust_tooltip_display(6, 3, 10, 18151, level, jobs) && level == 10 &&
          jobs == ((1u << 11) | (1u << 6)), "Phantom tooltip preserves ordinary jobs");
}
