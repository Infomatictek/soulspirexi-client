#pragma once

#include "../equipment_cells.hpp"
#include "item_pages_test.hpp"
#include "mastery_test.hpp"
#include "../soulspire/packets.hpp"
#include "../soulspire/ranged_slots.hpp"
#include "../soulspire/state.hpp"
#include "../soulspire/weapon_meshes.hpp"

#include <cstdint>
#include <cstring>
#include <string>

// Included by settings_test.cpp (Windows CI) and tests/ranged_equipment.cpp (Linux standalone) after check().
inline void put_u16_le_test(std::uint8_t* dst, std::uint16_t v) noexcept
{
    std::memcpy(dst, &v, sizeof(v));
}

inline void put_u32_le_test(std::uint8_t* dst, std::uint32_t v) noexcept
{
    std::memcpy(dst, &v, sizeof(v));
}

inline void emit_item_assign_test(vanacore::soulspire::EngineState& st, std::uint16_t pkt_id,
                                  std::uint8_t bag, std::uint8_t slot, std::uint16_t item_id,
                                  std::uint32_t qty, std::uint8_t status, std::uint64_t ts)
{
    if (pkt_id == 0x01Fu) {
        std::uint8_t pkt[16]{};
        put_u32_le_test(pkt + 4, qty);
        put_u16_le_test(pkt + 8, item_id);
        pkt[0x0A] = bag;
        pkt[0x0B] = slot;
        pkt[0x0C] = status;
        vanacore::soulspire::packets::on_incoming(st, 0x01Fu, pkt, sizeof(pkt), ts);
        return;
    }
    std::uint8_t pkt[44]{};
    put_u32_le_test(pkt + 4, qty);
    put_u16_le_test(pkt + 0x0C, item_id);
    pkt[0x0E] = bag;
    pkt[0x0F] = slot;
    pkt[0x10] = status;
    vanacore::soulspire::packets::on_incoming(st, 0x020u, pkt, sizeof(pkt), ts);
}

inline void emit_item_count_test(vanacore::soulspire::EngineState& st, std::uint8_t bag,
                                 std::uint8_t slot, std::uint32_t qty, std::uint8_t status, std::uint64_t ts)
{
    std::uint8_t pkt[12]{};
    put_u32_le_test(pkt + 4, qty);
    pkt[8] = bag;
    pkt[9] = slot;
    pkt[0x0A] = status;
    vanacore::soulspire::packets::on_incoming(st, 0x01Eu, pkt, sizeof(pkt), ts);
}

inline void emit_equip_slot_test(vanacore::soulspire::EngineState& st, std::uint8_t equip_slot,
                                 std::uint8_t bag, std::uint8_t inv_slot, std::uint64_t ts)
{
    std::uint8_t pkt[8]{};
    pkt[4] = inv_slot;
    pkt[5] = equip_slot;
    pkt[6] = bag;
    vanacore::soulspire::packets::on_incoming(st, 0x050u, pkt, sizeof(pkt), ts);
}

inline void check_spellfletcher_rules()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::ranged_slots;

    EngineState st;
    st.set_enabled(true);
    st.set_active_soul(100u, kJobRng, kBranchSpellfletcher, 10u, true, "test", 1u);

    constexpr std::uint16_t kShortbow = 17152;
    constexpr std::uint16_t kCrossbow = 17213;
    constexpr std::uint16_t kGun      = 17257;
    constexpr std::uint16_t kDagger   = 16448;
    constexpr std::uint16_t kOtherGrip = 19026;
    constexpr std::uint16_t kWoodArrow = 17318;
    constexpr std::uint16_t kBolt     = 17336;
    constexpr std::uint16_t kFireII   = 4753;

    // Main: RNG bows only, remapped from native Ranged slot 2.
    check(st.allows_equipment_slot(0u, kShortbow), "Spellfletcher Lv10 allows RNG bow in Main");
    check(!st.allows_equipment_slot(0u, kDagger) && !st.allows_equipment_slot(0u, kCrossbow) &&
              !st.allows_equipment_slot(0u, kGun),
          "Spellfletcher Lv10 blocks melee/crossbow/gun in Main");
    check(remapped_source_slot(kJobRng, kBranchSpellfletcher, 10u, kShortbow, 0u) == 2,
          "Spellfletcher remaps RNG bow Main validation to native slot 2");
    check(st.restricted_equipment_job(4u, kShortbow) == 0u,
          "Spellfletcher tooltip keeps RNG eligible for remapped bows");
    check(st.restricted_equipment_job(4u, kCrossbow) == (1u << kJobRng),
          "Spellfletcher tooltip restricts crossbows");

    // Sub: Tuning Fork (18798), Lens (18799), Seal (18800) only, all Lv10 in Spellfletcher.
    for (const std::uint16_t focus : {kFocusTuningFork, kFocusLens, kFocusSeal}) {
        check(st.allows_equipment_slot(1u, focus), "Spellfletcher Lv10 allows focus grip in Sub");
        const auto plan = plan_can_equip(kJobRng, kBranchSpellfletcher, 10u, focus, 1u, true, true, 2u);
        check(plan.decision == CanEquipDecision::Allow, "Spellfletcher Lv10 overrides focus grip level to Lv10");
        const auto unsafe_plan = plan_can_equip(kJobRng, kBranchSpellfletcher, 10u, focus, 1u, true, false, 0u);
        check(unsafe_plan.decision == CanEquipDecision::Deny, "Focus grip override refuses non-equipment object");
        unsigned lv = 55u;
        std::uint32_t jobs = 0x7FFFFEu;
        check(adjust_tooltip_display(kJobRng, kBranchSpellfletcher, 10u, focus, lv, jobs) && lv == 10u && jobs == (1u << kJobRng),
              "Spellfletcher tooltip shows Lv10 for focus grip");
        check(compare_eligibility_override(kJobRng, kBranchSpellfletcher, 10u, focus) == EquipOverride::Allow,
              "Spellfletcher focus grip highlights equippable at Lv10");
        check(allows_sub_weapon_equip(kJobRng, kBranchSpellfletcher, 10u, focus) &&
                  allows_main_with_sub_equip(kJobRng, kBranchSpellfletcher, 10u, kShortbow, focus),
              "Spellfletcher bow + focus grip passes Sub and Main-with-Sub gates");
    }
    check(!st.allows_equipment_slot(1u, kOtherGrip) && !st.allows_equipment_slot(1u, kDagger),
          "Spellfletcher blocks non-focus Sub items");

    // Real inventory scrolls must never be reinterpreted as equipment.
    constexpr std::uint16_t scrolls[] = {4752, 4757, 4762, 4767, 4772, 4777, 4716, 4717, 4665, 4651, 4656, 4609, 4751, 4662};
    for (const auto scroll : scrolls) {
        check(st.allows_equipment_slot(2u, scroll) && !st.allows_equipment_slot(0u, scroll) &&
                  !st.allows_equipment_slot(1u, scroll) && !st.allows_equipment_slot(3u, scroll),
              "Spellfletcher Lv10 allows elemental and support scrolls only in Ranged");
        check(classify_menu_candidate(kJobRng, kBranchSpellfletcher, 10u, scroll, 4u, true) ==
                  MenuFilterAction::AllowDirect,
              "Spellfletcher Ranged menu allows scroll directly without reading equipment slot mask");
        const auto plan = plan_can_equip(kJobRng, kBranchSpellfletcher, 10u, scroll, 2u, true, false, 0u);
        check(plan.decision == CanEquipDecision::Allow,
              "Spellfletcher Ranged scroll validates without equipment pointers");
        check(compare_eligibility_override(kJobRng, kBranchSpellfletcher, 10u, scroll) == EquipOverride::Allow,
              "Spellfletcher scroll compare eligibility succeeds safely without equipment pointers");
        check(!is_direct_usable_equip(kJobRng, kBranchSpellfletcher, 9, scroll, 2) &&
                  !is_direct_usable_equip(kJobRng, 1, 75, scroll, 2) &&
                  !is_direct_usable_equip(kJobWhm, 3, 75, scroll, 2),
              "No scroll override before unlock, on another Ranger Soul or on White Mage");
    }
    constexpr std::uint16_t rejected[] = {kShortbow, kFireII, 4610, 4652, 4657, 4692, 4718, 4850, 4663};
    for (const auto item : rejected)
        check(!st.allows_equipment_slot(2u, item) && !*spellfletcher_scroll_element(item),
              "Ranged denies bows, higher tiers and unrelated scrolls");

    // Ammo: RNG arrows only.
    check(st.allows_equipment_slot(3u, kWoodArrow) && !st.allows_equipment_slot(3u, kBolt),
          "Spellfletcher Ammo allows RNG arrows and denies bolts");

    // Lv9 gate and non-Spellfletcher isolation: Auge Grip/Daduchos Grip/Telopanos Grip keep retail level.
    st.update_live_job_level(kJobRng, 9u);
    check(st.allows_equipment_slot(2u, kShortbow) && st.allows_equipment_slot(0u, kDagger),
          "Spellfletcher Lv9 restores stock RNG slots");
    struct GripCase {
        std::uint8_t job, branch, level;
        EquipOverride expected;
    };
    constexpr GripCase cases[] = {
        {kJobRng, kBranchSpellfletcher, 9u, EquipOverride::None},
        {kJobRng, kBranchSpellfletcher, 10u, EquipOverride::Allow},
        {kJobRng, 1u, 10u, EquipOverride::None},
        {1u, 2u, 10u, EquipOverride::None},
    };
    for (const auto& entry : cases)
        check(equipment_level_job_override(entry.job, entry.branch, entry.level, kFocusTuningFork, 1u) == entry.expected,
              "Only Spellfletcher at Lv10 or higher gains the Auge Grip override");
}

inline void check_bladewheel_rules()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::ranged_slots;

    EngineState st;
    st.set_enabled(true);
    st.set_active_soul(200u, kJobDnc, kBranchBladewheel, 10u, true, "test", 1u);

    constexpr std::uint16_t kRogetsurin  = 18246; // retail Lv15 -> SQL Lv10
    constexpr std::uint16_t kPlatoonDisc = 18171; // Lv10 on Bladewheel
    constexpr std::uint16_t kDeathChak   = 18231; // retail BLU-only, Lv61 -> DNC Lv61
    constexpr std::uint16_t kMamoolbane  = 18692; // retail Lv70 -> SQL Lv75
    constexpr std::uint16_t kLamiabane   = 18693; // retail Lv70 -> SQL Lv75
    constexpr std::uint16_t kTrollbane   = 18694; // retail Lv70 -> SQL Lv75
    constexpr std::uint16_t kJinxDiscus  = 19261; // retail Lv83 -> SQL Lv75
    constexpr std::uint16_t kAliyat      = 19770; // retail Lv95 -> SQL Lv75
    constexpr std::uint16_t kHalakaala   = 21340; // retail Lv99 -> SQL Lv75
    constexpr std::uint16_t kBestasBane  = 21368; // retail Lv99 -> SQL Lv75
    constexpr std::uint16_t kDagger      = 16448;
    constexpr std::uint16_t kBoomerang   = 17280;
    constexpr std::uint16_t kStatAmmo    = 18136; // Morion Tathlum

    // Main/Sub chakrams, no Ranged chakrams, optional stat Ammo.
    check(st.allows_equipment_slot(0u, kRogetsurin) && st.allows_equipment_slot(1u, kRogetsurin),
          "Bladewheel Lv10 allows Rogetsurin in Main and Sub");
    check(!st.allows_equipment_slot(2u, kRogetsurin), "Bladewheel blocks chakrams in Ranged");
    check(!st.allows_equipment_slot(0u, kDagger) && !st.allows_equipment_slot(1u, kDagger) &&
              !st.allows_equipment_slot(0u, kBoomerang),
          "Bladewheel blocks daggers and non-chakram throwing weapons in Main/Sub");
    check(!st.allows_equipment_slot(3u, 18168u) && !st.allows_equipment_slot(3u, 17318u) &&
          !st.allows_equipment_slot(2u, kBoomerang), "Bladewheel blocks throwing ammo, arrows and Ranged weapons");
    check(st.allows_equipment_slot(3u, kStatAmmo), "Bladewheel preserves optional stat Ammo");
    check(plan_can_equip(kJobDnc, kBranchBladewheel, 10u, kRogetsurin, 0u, true, true, 4u).decision ==
              CanEquipDecision::Allow,
          "Bladewheel Lv10 accepts Rogetsurin Lv10 override in Main");
    check(plan_can_equip(kJobDnc, kBranchBladewheel, 10u, kRogetsurin, 1u, true, true, 4u).decision ==
              CanEquipDecision::Allow,
          "Bladewheel Lv10 accepts Rogetsurin Lv10 override in Sub");
    check(plan_can_equip(kJobDnc, kBranchBladewheel, 10u, kPlatoonDisc, 0u, true, true, 4u).decision ==
              CanEquipDecision::Allow,
          "Bladewheel Lv10 accepts Platoon Disc in either hand");

    // Death Chakram job override (DNC) at Lv61.
    check(plan_can_equip(kJobDnc, kBranchBladewheel, 60u, kDeathChak, 0u, true, true, 4u).decision ==
              CanEquipDecision::Deny,
          "Bladewheel Lv60 rejects Lv61 Death Chakram");
    check(plan_can_equip(kJobDnc, kBranchBladewheel, 61u, kDeathChak, 0u, true, true, 4u).decision ==
              CanEquipDecision::Allow,
          "Bladewheel Lv61 allows Death Chakram with DNC job override");
    unsigned lv = 61u;
    std::uint32_t jobs = 1u << 16; // Retail BLU only
    check(adjust_tooltip_display(kJobDnc, kBranchBladewheel, 61u, kDeathChak, lv, jobs) &&
              lv == 61u && jobs == kJobMaskDnc,
          "Bladewheel tooltip overrides Death Chakram jobs to DNC");

    // Lv70..74 must deny Mamoolbane/Lamiabane/Trollbane (SQL raised retail Lv70 -> Lv75).
    for (const std::uint16_t bane : {kMamoolbane, kLamiabane, kTrollbane}) {
        check(plan_can_equip(kJobDnc, kBranchBladewheel, 74u, bane, 0u, true, true, 4u).decision ==
                  CanEquipDecision::Deny,
              "Bladewheel Lv74 rejects Lv75-overridden bane chakram");
        check(compare_eligibility_override(kJobDnc, kBranchBladewheel, 74u, bane) == EquipOverride::Deny,
              "Bladewheel Lv74 dims Lv75-overridden bane chakram");
        check(plan_can_equip(kJobDnc, kBranchBladewheel, 75u, bane, 0u, true, true, 4u).decision ==
                  CanEquipDecision::Allow,
              "Bladewheel Lv75 accepts Lv75 bane chakram");
    }

    // Endgame backports (retail Lv83/95/99 -> SQL Lv75) allowed at Lv75.
    for (const std::uint16_t endg : {kJinxDiscus, kAliyat, kHalakaala, kBestasBane}) {
        check(plan_can_equip(kJobDnc, kBranchBladewheel, 75u, endg, 0u, true, true, 4u).decision ==
                  CanEquipDecision::Allow &&
                  plan_can_equip(kJobDnc, kBranchBladewheel, 75u, endg, 1u, true, true, 4u).decision ==
                  CanEquipDecision::Allow,
              "Bladewheel Lv75 accepts Lv75-backported chakram in Main/Sub");
        unsigned tlv = 99u;
        std::uint32_t tjobs = 0u;
        check(adjust_tooltip_display(kJobDnc, kBranchBladewheel, 75u, endg, tlv, tjobs) && tlv == 75u &&
                  tjobs == kJobMaskDnc,
              "Bladewheel tooltip displays Lv75 DNC for backported chakram");
    }

    // Dual-chakram sub / main-with-sub pairing and Lv9 deactivation.
    check(allows_sub_weapon_equip(kJobDnc, kBranchBladewheel, 75u, kHalakaala) &&
              allows_main_with_sub_equip(kJobDnc, kBranchBladewheel, 75u, kMamoolbane, kHalakaala),
          "Bladewheel Lv75 allows paired chakrams in Main/Sub");
    check(!allows_sub_weapon_equip(kJobDnc, kBranchBladewheel, 74u, kMamoolbane),
          "Bladewheel Lv74 blocks under-leveled Sub chakram");
    st.update_live_job_level(kJobDnc, 9u);
    check(st.allows_equipment_slot(0u, kDagger) && st.allows_equipment_slot(2u, kRogetsurin),
          "Bladewheel Lv9 restores stock DNC slots");
}

inline void check_flintlock_and_other_jobs()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::ranged_slots;

    // Flintlock regression: COR guns in Main/Sub, bullets in Ranged.
    check(remapped_source_slot(kJobCor, kBranchFlintlock, 10u, 17257u, 1u) == 2 &&
              remapped_source_slot(kJobCor, kBranchFlintlock, 10u, 17340u, 2u) == 3,
          "Flintlock gun/bullet remapping remains intact");
    check(allows_sub_weapon_equip(kJobCor, kBranchFlintlock, 10u, 17257u),
          "Flintlock offhand gun remains allowed");
    constexpr std::uint8_t levels[] = {9u, 10u, 75u};
    for (const auto level : levels)
        check(remapped_source_slot(kJobCor, kBranchFlintlock, level, 17257u, 0u) == (level < 10u ? -1 : 2),
              "Flintlock remaps guns at Lv10 and above");

    // Other jobs and other RNG/DNC Souls remain completely unchanged.
    for (std::uint8_t job = 1u; job <= 22u; ++job) {
        for (std::uint8_t branch = 1u; branch <= 3u; ++branch) {
            if ((job == kJobRng && branch == kBranchSpellfletcher) ||
                (job == kJobDnc && branch == kBranchBladewheel) ||
                (job == kJobCor && branch == kBranchFlintlock))
                continue;
            check(slot_decision(job, branch, 75u, 0u, 16448u) == SlotDecision::Unmanaged &&
                      slot_decision(job, branch, 75u, 2u, 17152u) == SlotDecision::Unmanaged &&
                      slot_decision(job, branch, 75u, 2u, 18246u) == SlotDecision::Unmanaged &&
                      remapped_source_slot(job, branch, 75u, 17152u, 0u) == -1 &&
                      remapped_source_slot(job, branch, 75u, 18246u, 0u) == -1 &&
                      equipment_level_job_override(job, branch, 75u, kFocusTuningFork, 1u) == EquipOverride::None &&
                      equipment_level_job_override(job, branch, 75u, 18246u, 0u) == EquipOverride::None,
                  "Other jobs and Souls remain unmodified");
        }
    }
}

inline void check_ranged_packet_tracking()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::ranged_slots;

    EngineState st;
    st.set_enabled(true);
    st.set_active_soul(300u, kJobRng, kBranchSpellfletcher, 10u, true, "test", 1u);

    // Duplicate copies of Scroll of Fire in bag 0 slots 12 and 29, plus Blizzard in slot 31.
    emit_item_assign_test(st, 0x020u, 0u, 12u, 4752u, 1u, 0u, 10u);
    emit_item_assign_test(st, 0x020u, 0u, 29u, 4752u, 1u, 0u, 11u);
    emit_item_assign_test(st, 0x01Fu, 0u, 31u, 4757u, 1u, 0u, 12u);
    emit_item_assign_test(st, 0x020u, 0u, 4u, 17152u, 1u, 0u, 13u);  // Shortbow
    emit_item_assign_test(st, 0x020u, 0u, 5u, 18798u, 1u, 0u, 14u);  // Auge Grip
    emit_item_assign_test(st, 0x020u, 0u, 6u, 17318u, 12u, 0u, 15u); // Wooden Arrow x12

    // Server confirms bindings via normal 0x050 Equipment packets (exact bound scroll index = 29).
    emit_equip_slot_test(st, 0u, 0u, 4u, 20u);
    emit_equip_slot_test(st, 1u, 0u, 5u, 21u);
    emit_equip_slot_test(st, 2u, 0u, 29u, 22u);
    emit_equip_slot_test(st, 3u, 0u, 6u, 23u);

    auto snap = st.ranged_equipment();
    check(snap.active && snap.scroll_bound && std::string(snap.scroll_element) == "Fire" &&
              std::string(snap.focus_kind) == "tuning_fork" &&
              snap.ranged.bag == 0u && snap.ranged.inv_slot == 29u && snap.ranged.item_id == 4752u &&
              snap.ranged.status == EquipmentTracker::kStatusEquipped,
          "Spellfletcher server-confirmed 0x050 tracks exact bound scroll index 29");
    check(snap.owned_scrolls.size() == 3u &&
              !snap.owned_scrolls[0].bound && snap.owned_scrolls[0].inv_slot == 12u &&
              snap.owned_scrolls[1].bound && snap.owned_scrolls[1].inv_slot == 29u &&
              !snap.owned_scrolls[2].bound && snap.owned_scrolls[2].inv_slot == 31u,
          "Duplicate scroll copies distinguish unbound slot 12 from server-bound slot 29");

    // Removing the unbound copy in slot 12 leaves bound slot 29 intact.
    emit_item_count_test(st, 0u, 12u, 0u, 0u, 24u);
    snap = st.ranged_equipment();
    check(snap.scroll_bound && snap.ranged.inv_slot == 29u && snap.owned_scrolls.size() == 2u,
          "Removing unbound duplicate copy preserves bound scroll index 29");

    // Last arrow consumed via 0x01E qty=0 clears Ammo slot cleanly.
    emit_item_count_test(st, 0u, 6u, 0u, 0u, 25u);
    check(!st.equipped_slot(3u).equipped, "Consuming last arrow clears server-confirmed Ammo slot");

    // Unequipping scroll via 0x050 inv_slot=0 releases Ranged binding while preserving inventory copy.
    emit_equip_slot_test(st, 2u, 0u, 0u, 26u);
    emit_item_count_test(st, 0u, 29u, 1u, 0u, 27u);
    snap = st.ranged_equipment();
    check(!snap.scroll_bound && !snap.ranged.equipped && snap.owned_scrolls.size() == 2u,
          "Unequipping scroll via 0x050 releases binding without spending inventory item");

    // Bladewheel: two identical Platoon Discs in bag 0 slots 7 and 8 + legacy Ranged migration.
    st.set_active_soul(300u, kJobDnc, kBranchBladewheel, 75u, true, "test", 30u);
    emit_item_assign_test(st, 0x020u, 0u, 7u, 18171u, 1u, 0u, 31u);
    emit_item_assign_test(st, 0x020u, 0u, 8u, 18171u, 1u, 0u, 32u);
    emit_equip_slot_test(st, 2u, 0u, 7u, 33u); // Legacy Ranged chakram
    snap = st.ranged_equipment();
    check(snap.legacy_ranged_chakram && !snap.main_chakram,
          "Bladewheel detects legacy Ranged chakram for migration hint");
    // Player explicitly moves slot 7 from Ranged -> Main, and equips second identical ring slot 8 in Sub.
    emit_equip_slot_test(st, 0u, 0u, 7u, 34u);
    emit_equip_slot_test(st, 1u, 0u, 8u, 35u);
    snap = st.ranged_equipment();
    check(snap.main_chakram && snap.sub_chakram && !snap.legacy_ranged_chakram &&
              snap.main.inv_slot == 7u && snap.sub.inv_slot == 8u,
          "Bladewheel tracks two distinct identical chakram instances and deduplicates legacy Ranged slot");

    // Out-of-order 0x050 before 0x020 resolves cleanly once item arrives, and zone-out clears state.
    std::uint8_t zone_out[8]{};
    zone_out[4] = 2u;
    packets::on_incoming(st, 0x00Bu, zone_out, sizeof(zone_out), 40u);
    check(!st.equipped_slot(0u).equipped && !st.equipped_slot(1u).equipped,
          "Zone-out clears stale server-confirmed equipment bindings");
    emit_equip_slot_test(st, 2u, 0u, 15u, 41u);
    emit_item_assign_test(st, 0x020u, 0u, 15u, 4777u, 1u, 5u, 42u);
    st.set_active_soul(300u, kJobRng, kBranchSpellfletcher, 20u, true, "test", 43u);
    snap = st.ranged_equipment();
    check(snap.scroll_bound && snap.ranged.inv_slot == 15u && std::string(snap.scroll_element) == "Water",
          "Out-of-order 0x050 before 0x020 resolves bound scroll cleanly");

    // A quantity-only packet can have a zero lock flag even for equipped ammo.
    emit_item_count_test(st, 0u, 15u, 1u, 0u, 43u);
    check(st.ranged_equipment().scroll_bound, "Count refresh preserves live slot");
    // Truncated packets must be ignored safely.
    std::uint8_t short_pkt[4]{};
    packets::on_incoming(st, 0x01Eu, short_pkt, sizeof(short_pkt), 44u);
    packets::on_incoming(st, 0x01Fu, short_pkt, sizeof(short_pkt), 45u);
    packets::on_incoming(st, 0x020u, short_pkt, sizeof(short_pkt), 46u);
    packets::on_incoming(st, 0x050u, short_pkt, sizeof(short_pkt), 47u);
    check(st.ranged_equipment().scroll_bound, "Truncated inventory/equip packets are ignored safely");
    std::uint8_t clear[8]{};
    packets::on_incoming(st, 0x04Fu, clear, sizeof(clear), 48u);
    snap = st.ranged_equipment();
    check(!snap.scroll_bound && snap.owned_scrolls.size() == 1u, "Equipment clear preserves inventory");
}

inline void check_bow_carry()
{
    using namespace vanacore::soulspire;
    EngineState st;
    st.set_enabled(true);
    st.set_active_soul(300, 11, 3, 10, true, "test", 1);
    check(!st.should_carry_bow(300, 1), "no bow without Main");
    emit_item_assign_test(st, 0x020, 0, 4, 17152, 1, 0, 10);
    emit_equip_slot_test(st, 0, 0, 4, 11);
    check(st.should_carry_bow(300, 12), "Spellfletcher carries Main bow without requiring a scroll");
    emit_item_assign_test(st, 0x020, 0, 4, 17167, 1, 5, 12);
    check(!st.should_carry_bow(300, 12), "slot reuse invalidates the previous bow binding");
    emit_equip_slot_test(st, 0, 0, 4, 13);
    check(st.should_carry_bow(300, 13) && bow_carry::model(37), "Royal Archer's Longbow is eligible while idle");
    check(bow_carry::model(50) && bow_carry::model(86) && !bow_carry::model(0) &&
          !bow_carry::model(57) && !bow_carry::model(256), "ignore empty, firearm and paired pistol models");
    st.upsert_peer_soul(301, 11, 3, 0, 10);
    check(st.should_carry_bow(300, 12, true) && !st.should_carry_bow(301, 12, true),
          "only the local Spellfletcher has the equipped ready stance");
    check(st.should_carry_bow(301, 12) && !st.should_carry_bow(301, 120011), "only current Spellfletcher peers");
    auto action = [&](unsigned category, std::uint32_t arg, std::uint64_t now) {
        std::uint8_t packet[16]{};
        put_u32_le_test(packet + 5, 300);
        put_u32_le_test(packet + 10, category * 4 + (arg << 6));
        packet[14] = static_cast<std::uint8_t>(arg >> 26);
        packets::on_incoming(st, 0x028, packet, sizeof packet, now);
    };
    action(12, 0x676C6163u, 50);
    check(!st.should_carry_bow(300, 60, true), "yield the ready bow during the native draw");
    check(!st.should_carry_bow(300, 60) && st.should_carry_bow(301, 60), "draw only frees the firing actor's bow");
    action(2, 0x676C6873u, 500);
    check(!st.should_carry_bow(300, 1299, true) && st.should_carry_bow(300, 1300, true) &&
          !st.should_carry_bow(300, 1300), "resume the hand during follow-through without stowing");
    check(!st.should_carry_bow(300, 600) && st.should_carry_bow(300, 2500), "return after ranged recovery");
    action(12, 0x676C7073u, 2600);
    check(!st.should_carry_bow(300, 2799, true) && st.should_carry_bow(300, 2800, true),
          "interrupted shot recovers to low ready");
    check(st.should_carry_bow(300, 4600), "interruption ends the draw");
    action(3, 1, 4600);
    check(!st.should_carry_bow(300, 5500, true), "weapon skills retain their full recovery");
    check(st.should_carry_bow(300, 6600, true), "ready after skill");
    st.set_active_soul(300, 11, 1, 75, true, "test", 6700);
    check(!st.should_carry_bow(300, 6701) && !st.should_carry_bow(300, 6701, true), "no carry on other Ranger branches");
    st.set_active_soul(300, 11, 3, 9, true, "test", 6800);
    check(!st.should_carry_bow(300, 6801) && !st.should_carry_bow(300, 6801, true), "no carry below Soul unlock");
    st.reset_session();
    check(!st.should_carry_bow(301, 6900), "remove peer carry on zoning");
}

inline void check_bow_transforms()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::hooks;
    constexpr std::uint32_t arrow[] = {80}, limbs[] = {82,78,81,80}, wrong[] = {78,79,80,81};
    float matrices[108 * 16]{};
    for (unsigned i = 0; i < 108; ++i) {
        auto* joint = matrices + 16 * i;
        joint[0] = joint[5] = joint[10] = joint[15] = 1.f;
    }
    float* spine = matrices + 3 * 16;
    spine[12] = 4.f; spine[13] = 3.f; spine[14] = 2.f;
    float* bowPalm = matrices + 52 * 16;
    bowPalm[12] = .48f; bowPalm[13] = -1.08f; bowPalm[14] = .25f;
    auto* chest = matrices + 28 * 16;
    // Tag 7 is oriented up, back, right. The waist is behind the rib
    // cage in idle and underneath it when leaning into a stride.
    constexpr float idle[] = {0,-1,0,0, 0,0,1,0, -1,0,0,0, 4,2.85f,1.95f,1};
    std::copy_n(idle, 16, chest);
    matrices[80 * 16 + 13] = -.74f; // The projectile joint starts at full draw.
    float original[std::size(matrices)];
    std::memcpy(original, matrices, sizeof matrices);
    check(!prepare_bow_pose(matrices, 3, 28, 37, arrow, 1, 1) &&
          !prepare_bow_pose(matrices, 3, 28, 37, wrong, 4, 4) &&
          !prepare_bow_pose(matrices, 3, 28, 37, limbs, 4, 9) &&
          !prepare_bow_pose(matrices, 3, 28, 57, limbs, 4, 4) &&
          !std::memcmp(original, matrices, sizeof matrices),
          "keep the arrow hidden and reject unknown tables without touching the rig");
    check(!prepare_bow_pose(matrices, 3, 0, 37, limbs, 4, 4) &&
          !prepare_bow_pose(matrices, 3, 255, 37, limbs, 4, 4) &&
          !prepare_bow_pose(matrices, 3, 3, 37, limbs, 4, 4) &&
          !prepare_bow_pose(matrices, 3, 80, 37, limbs, 4, 4) &&
          !std::memcmp(original, matrices, sizeof matrices),
          "reject a missing chest or one aliased to the waist or bow");
    check(prepare_bow_pose(matrices, 3, 28, 37, limbs, 4, 4) && g_tls_saved_main_weapon_bone.count == 4,
          "carry the Hume female bow independently of the arrow and mesh order");
    const auto* grip = matrices + 78 * 16;
    const auto rigid = [&]() {
        for (int i = 0; i < 3; ++i)
            for (int j = i; j < 3; ++j) {
                float dot = 0;
                for (int k = 0; k < 3; ++k)
                    dot += grip[4*i+k] * grip[4*j+k];
                if (!(std::abs(dot - (i == j ? .82f*.82f : 0.f)) < .00001f))
                    return false;
            }
        return true;
    };
    check(std::abs(grip[14] - 2.093f) < .001f && std::abs(grip[13] - 2.66f) < .001f &&
          grip[12] > 4.f && grip[12] < 4.05f && grip[8] > .39f && grip[9] < -.66f && rigid(),
          "fit the Hume female grip high between the shoulder blades with a diagonal span");
    const float idleSlope = grip[10];
    auto point = [&](int joint, float y, float z, int axis) {
        const float* m = matrices + joint * 16;
        return m[12+axis] + y * m[4+axis] + z * m[8+axis];
    };
    auto straight = [&](float y, float z) {
        for (int j = 0; j < 3; ++j) {
            const auto middle = point(80, .003f, 0, j);
            const auto ends = point(81, y, z, j) + point(82, y, -z, j);
            if (!(std::abs(middle - .5f * ends) < .0001f))
                return false;
        }
        return true;
    };
    check(straight(-.25f, .412f), "Royal Archer's Longbow string rests on the line between the tips");
    g_tls_saved_main_weapon_bone.restore();
    check(!std::memcmp(original, matrices, sizeof matrices) && !g_tls_saved_main_weapon_bone.count,
          "restore the original shot and arrow matrices byte for byte");
    constexpr std::uint32_t small[] = {45,47,48,49};
    check(!prepare_bow_pose(matrices, 3, 0, 37, limbs, 4, 4, 67) &&
          !prepare_bow_pose(matrices, 3, 0, 37, small, 4, 4, 52) &&
          !prepare_bow_pose(matrices, 3, 0, 37, arrow, 1, 1, 52),
          "do not attach to the string hand, another race, or the projectile");
    check(prepare_bow_pose(matrices, 3, 0, 37, limbs, 4, 4, 52) &&
          std::equal(grip + 12, grip + 15, bowPalm + 12) && grip[0] == .9f && straight(-.25f, .412f),
          "low ready rests the string and anchors to the native firing palm");
    g_tls_saved_main_weapon_bone.restore();
    check(!std::memcmp(original, matrices, sizeof matrices), "hand placement leaves the next native shot intact");
    check(prepare_bow_pose(matrices, 3, 0, 86, small, 4, 4) && point(49, -.245f, -.709f, 1) < 3.29f,
          "Tarutaru lower limb clears the ground on the asymmetric longbow");
    g_tls_saved_main_weapon_bone.restore();
    constexpr std::uint32_t extra[] = {78,82,81,80,7,13};
    check(prepare_bow_pose(matrices, 3, 28, 122, extra, 6, 6) &&
          !std::memcmp(matrices, original, 78 * 16 * sizeof(float)),
          "variant tables never move extra body joints");
    g_tls_saved_main_weapon_bone.restore();
    constexpr float run[] = {0,-.8660254f,-.5f,0, 0,-.5f,.8660254f,0, -1,0,0,0, 4,2.87f,1.9f,1};
    std::copy_n(run, 16, chest);
    check(prepare_bow_pose(matrices, 3, 28, 37, limbs, 4, 4) &&
          grip[10] < idleSlope - .20f && grip[14] < 2.f &&
          rigid() && straight(-.25f, .412f) && !std::memcmp(chest, run, sizeof run),
          "lean with the running chest even when the waist stays upright, keeping the string straight");
    g_tls_saved_main_weapon_bone.restore();
    std::copy_n(idle, 16, chest);
    check(!std::memcmp(original, matrices, sizeof matrices), "no carry transforms leak out of a stride");
    spine[0] = 0; spine[2] = -1; spine[8] = 1; spine[10] = 0;
    constexpr float turned[] = {0,-1,0,0, 1,0,0,0, 0,0,1,0, 3.95f,2.85f,2,1};
    std::copy_n(turned, 16, chest);
    check(prepare_bow_pose(matrices, 3, 28, 50, limbs, 4, 4) && std::abs(grip[12] - 4.093f) < .001f && grip[14] < 2.f &&
          straight(-.247f, .159f), "shortbow has its own rest depth and follows turns");
    g_tls_saved_main_weapon_bone.restore();
    chest[5] = chest[4] = 0;
    check(!prepare_bow_pose(matrices, 3, 28, 37, limbs, 4, 4), "reject an inactive chest");
    std::copy_n(turned, 16, chest);
    spine[5] = 0;
    check(!prepare_bow_pose(matrices, 3, 28, 37, limbs, 4, 4), "reject invalid skeletons");
}

inline void check_native_scroll_menu()
{
    using namespace vanacore::soulspire;
    EngineState st;
    st.set_enabled(true);
    st.set_active_soul(300, 11, 3, 10, true, "test", 1);
    const std::uint16_t ids[] = {4752, 4767, 4757, 4762, 4772, 4777, 4752, 4753, 4757, 4762};
    for (std::uint8_t i = 0; i < 10; ++i)
        emit_item_assign_test(st, 0x020, i == 8 ? 8 : 0, 65 - i, ids[i], 1, i == 9 ? 1 : 0, 5);
    for (std::uint8_t i = 0; i < 6; ++i)
        check(st.show_scroll_row(0, 65 - i, ids[i]), "Ranged shows each starter scroll without equipment metadata");
    check(!st.show_scroll_row(0, 65, 4767) && !st.show_scroll_row(0, 64, 4752), "match exact Fire and Stone copies");
    check(!st.show_scroll_row(0, 58, 4753) && !st.show_scroll_row(8, 57, 4757) &&
          !st.show_scroll_row(0, 56, 4762) && !st.show_scroll_row(8, 65, 4752), "exclude higher tier, wardrobe and busy");
    check(!st.show_scroll_row(0, 0, 4752) && !st.show_scroll_row(0, 81, 4752), "reject invalid slots");
    emit_equip_slot_test(st, 2, 0, 59, 8);
    check(st.show_scroll_row(0, 59, 4752) && st.show_scroll_row(0, 65, 4752), "bound duplicate stays removable");
    emit_item_assign_test(st, 0x020, 0, 65, 4752, 2, 0, 9);
    check(!st.show_scroll_row(0, 65, 4752), "exclude invalid quantity");
    st.set_active_soul(300, 11, 2, 10, true, "test", 10);
    check(!st.show_scroll_row(0, 64, 4767), "other Rangers retain stock rows");
    st.set_active_soul(300, 11, 3, 9, true, "test", 11);
    check(!st.show_scroll_row(0, 64, 4767), "no scroll rows below unlock");
    st.set_active_soul(300, 11, 3, 10, true, "test", 12);
    st.set_enabled(false);
    check(!st.show_scroll_row(0, 64, 4767), "disabled engine retains stock rows");
}

inline void check_support_scrolls()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::equipstats;
    EngineState st;
    st.set_enabled(true);
    st.set_active_soul(300, 11, 3, 10, true, "test", 1);
    struct Page { std::uint16_t item; const char* name; const char* element; };
    constexpr Page pages[] = {
        {4716, "Regen", "Fire"}, {4717, "Refresh", "Ice"}, {4665, "Haste", "Wind"},
        {4651, "Protect", "Earth"}, {4656, "Shell", "Lightning"}, {4609, "Cure", "Water"},
        {4751, "Erase", "Wind"}, {4662, "Stoneskin", "Earth"},
    };
    std::uint64_t time = 2;
    for (const auto& page : pages) {
        emit_item_assign_test(st, 0x020, 0, 80, page.item, 1, 0, time++);
        check(st.show_scroll_row(0, 80, page.item) && !st.ranged_equipment().scroll_bound,
              "An available support scroll is selectable but not bound until confirmation");
        emit_equip_slot_test(st, 2, 0, 80, time++);
        const auto snap = st.ranged_equipment();
        check(snap.scroll_bound && snap.scroll_support && snap.ranged.item_id == page.item &&
                  std::string(snap.scroll_name) == page.name && std::string(snap.scroll_element) == page.element,
              "Support scroll identity and attunement match server equipment");
        check(snap.owned_scrolls.size() == 1 && snap.owned_scrolls[0].bound && snap.owned_scrolls[0].support &&
                  std::string(snap.owned_scrolls[0].name) == page.name && std::string(snap.owned_scrolls[0].element) == page.element,
              "Owned scroll identifies the exact support page even when elements coincide");
        std::vector<Cell> stats;
        add_spellfletcher_cells(stats, st);
        check(stats.size() == 3 && std::string(stats[0].value) == std::string(page.name) + " #80" &&
                  std::string(stats[1].value) == page.element && std::string(stats[2].value) == "None",
              "Equipment reports the full support scroll name, inventory index, element and missing focus");
        emit_equip_slot_test(st, 2, 0, 0, time++);
        const auto released = st.ranged_equipment();
        check(!released.scroll_bound && !released.scroll_support && !*released.scroll_name && !*released.scroll_element &&
                  released.owned_scrolls.size() == 1 && !released.owned_scrolls[0].bound,
              "Unequip clears support metadata and releases the original item");
    }

    // One more Stoneskin alongside the copy in slot 80 and a same-element base scroll.
    emit_item_assign_test(st, 0x01F, 0, 1, 4662, 1, 0, time++);
    emit_item_assign_test(st, 0x020, 0, 2, 4767, 1, 0, time++);
    emit_item_assign_test(st, 0x020, 0, 3, 4651, 1, 1, time++);
    emit_item_assign_test(st, 0x020, 8, 4, 4662, 1, 0, time++);
    emit_item_assign_test(st, 0x020, 0, 5, 4609, 2, 0, time++);
    emit_equip_slot_test(st, 2, 0, 80, time++);
    const auto bound = st.ranged_equipment();
    check(bound.owned_scrolls.size() == 3 && !bound.owned_scrolls[0].bound && !bound.owned_scrolls[1].support &&
              bound.owned_scrolls[2].bound && bound.owned_scrolls[2].inv_slot == 80 &&
              st.show_scroll_row(0, 1, 4662) && st.show_scroll_row(0, 80, 4662),
          "Duplicate support scrolls and same-element base scrolls stay distinct");
    check(!st.show_scroll_row(0, 2, 4662) && !st.show_scroll_row(0, 3, 4651) &&
              !st.show_scroll_row(8, 4, 4662) && !st.show_scroll_row(0, 5, 4609),
          "Reject wrong slot, locked, wardrobe and stacked support copies");
    st.update_live_job_level(11, 9);
    check(!st.show_scroll_row(0, 80, 4662) && !st.ranged_equipment().scroll_support &&
              st.ranged_equipment().owned_scrolls.empty(), "Level sync hides the support scroll and inventory choices");
    st.update_live_job_level(11, 10);
    emit_equip_slot_test(st, 2, 0, 0, time++);
    emit_equip_slot_test(st, 2, 0, 2, time++);
    std::vector<Cell> stats;
    add_spellfletcher_cells(stats, st);
    check(!st.ranged_equipment().scroll_support && stats.size() == 2 && std::string(stats[0].value) == "Earth #2" &&
              st.show_scroll_row(0, 80, 4662) && st.show_scroll_row(0, 1, 4662),
          "Returning to an elemental scroll preserves the original element and index display");
}

inline void check_intercessor_spears()
{
    using namespace vanacore::soulspire::ranged_slots;
    constexpr LevelRule spears[] = {{16833, 10}, {16835, 24}, {16836, 36}, {16839, 57}, {16842, 65}};
    for (const auto& [item, level] : spears) {
        check(compare_eligibility_override(3, 3, level, item) == EquipOverride::Allow,
              "Intercessor spear is highlighted at unlock");
        check(plan_can_equip(3, 3, level, item, 0, true, true, 1).decision == CanEquipDecision::Allow,
              "Intercessor can equip an unlocked spear in Main");
        check(plan_can_equip(3, 3, level - 1, item, 0, true, true, 1).decision != CanEquipDecision::Allow,
              "no early spear override");
        check(plan_can_equip(3, 3, level, item, 1, true, true, 1).decision == CanEquipDecision::Deny &&
              plan_can_equip(3, 3, level, item, 0, true, true, 2).decision == CanEquipDecision::Deny &&
              plan_can_equip(3, 3, level, item, 0, true, false, 0).decision == CanEquipDecision::Deny &&
              plan_can_equip(3, 3, level, item, 0, false, true, 1).decision == CanEquipDecision::Deny,
              "respect slot, metadata and config restrictions");
        unsigned shown = 7;
        std::uint32_t jobs = 1u << 14;
        check(adjust_tooltip_display(3, 3, 10, item, shown, jobs) && shown == level &&
              jobs == ((1u << 14) | (1u << 3)), "Intercessor tooltip retains native jobs");
        for (const auto branch : {1, 2})
            check(equipment_level_job_override(3, branch, 75, item, 0) == EquipOverride::None,
                  "no Bishop or Penitent spear override");
        for (std::uint8_t job = 1; job <= 22; ++job) {
            const auto expected = job == kJobWhm ? EquipOverride::Allow : EquipOverride::None;
            check(compare_eligibility_override(job, 3, 75, item) == expected,
                  "only Intercessor overrides stock spear eligibility");
        }
    }
    check(compare_eligibility_override(3, 3, 75, 16834) == EquipOverride::None,
          "unlisted polearms use stock checks");
}

inline void check_elvaan_axes()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::hooks;
    const float basis[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float waist[3] = {0, .24f, 0};
    const float chest[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,-.24f,0,1};
    // Synthetic shallow carry, with a weapon joint below the crossing point.
    // Mirroring just this joint and doubling the 9 degree angle leaves the
    // two heads less than 20 cm apart on a 1.2 m shaft.
    for (const auto sub : {94u, 48u}) {
        for (const float side : {1.f, -1.f}) {
            const float dx = side * .15643447f, dy = .98768834f;
            const float axe[16] = {dy,-dx,0,0, dx,dy,0,0, 0,0,1,0, .2f*dx,.2f*dy,.26f,1};
            BackCrossPivot pivot{};
            float off[16]{}, old[16]{};
            float rel[3]{}, shaft[3]{};
            check(compute_weapon_pose_in_basis(axe, basis, waist, rel, shaft) &&
                  elvaan_axe_pivot(sub, waist, chest, basis, axe, pivot) &&
                  compute_crossed_back_weapon_matrix(axe, basis, waist, .038f, off, &pivot) &&
                  compute_crossed_back_weapon_matrix(axe, basis, waist, .038f, old),
                  "Elvaan uses the wearer's waist and chest for the stowed axe");
            const float head = axe[12] - .8f * axe[4];
            const float other = off[12] - .8f * off[4];
            check(std::fabs(head - (old[12] - .8f * old[4])) < .20f &&
                  head * other < 0 && std::fabs(head - other) > .45f &&
                  (axe[12] + .4f * axe[4]) * (off[12] + .4f * off[4]) < 0,
                  "Elvaan axe heads separate over opposite shoulders and handles cross");
            check(std::fabs(off[12] - .2f * off[4]) < .0001f &&
                  std::fabs(off[13] - .2f * off[5]) < .0001f &&
                  std::fabs(off[14] - .298f) < .0001f &&
                  std::fabs(off[0]*off[5] - off[1]*off[4] - 1.f) < .0001f,
                  "Elvaan rotation keeps mid-back crossing, depth and scale");
            const float stride[16] = {0,0,1,0, 0,1,0,0, -1,0,0,0, 13,1,7,1};
            float delta[16]{}, moving[16]{}, replay[16]{}, expected[16]{};
            bool ok = compute_local_rigid_delta(off, axe, delta) &&
                      apply_local_rigid_delta(axe, stride, moving) &&
                      apply_local_rigid_delta(delta, moving, replay) &&
                      apply_local_rigid_delta(off, stride, expected);
            for (int i = 0; i < 16; ++i)
                ok = ok && std::fabs(replay[i] - expected[i]) < .0001f;
            check(ok, "Elvaan cached offhand follows turns and strides rigidly");
        }
    }
    BackCrossPivot pivot{};
    for (const auto sub : {20u, 96u, 67u, 107u, 97u, 0u, 255u})
        check(!elvaan_axe_pivot(sub, waist, chest, basis, basis, pivot),
              "Other skeletons keep the original holster transform");
    float bad[16]{};
    check(!elvaan_axe_pivot(94, waist, bad, basis, basis, pivot) &&
          !elvaan_axe_pivot(48, waist, nullptr, basis, basis, pivot),
          "Unready chest does not produce an Elvaan fit");
    std::memcpy(bad, chest, sizeof bad);
    bad[13] = .6f;
    check(!elvaan_axe_pivot(94, waist, bad, basis, basis, pivot), "Reject chest below waist");

    for (const float degrees : {42.f, 43.f, 44.9f, 45.1f, 47.f, 51.f}) {
        const float roll = degrees * 3.14159265f / 180.f;
        const float x = std::sin(roll), y = std::cos(roll);
        const float axe[16] = {y,-x,0,0, x,y,0,0, 0,0,1,0, .2f*x,.2f*y,.25f,1};
        float off[16]{};
        check(elvaan_axe_pivot(94, waist, chest, basis, axe, pivot) &&
              compute_crossed_back_weapon_matrix(axe, basis, waist, .038f, off, &pivot) &&
              std::fabs(off[4]+x) < .0001f && std::fabs(off[5]-y) < .0001f,
              "Steep Elvaan diagonals keep the blade above the grip across 45 degrees");
    }
    for (float x : {-.005f, -.0f, .0f, .005f}) {
        const float axe[16] = {1,-x,0,0, x,1,0,0, 0,0,1,0, -.08f,.2f,.26f,1};
        float off[16]{};
        check(elvaan_axe_pivot(48, waist, chest, basis, axe, pivot) &&
              compute_crossed_back_weapon_matrix(axe, basis, waist, .038f, off, &pivot) &&
              off[12] - .8f * off[4] > .40f, "Near vertical, grip offset keeps the blade on one side");
    }

    for (const unsigned fps : {30u, 60u, 120u, 240u}) {
        HolsteredCrossCache sample{};
        sample.bone_count = 1;
        float delta[kMaxSavedWeaponBones][16]{};
        std::memcpy(delta[0], basis, sizeof delta[0]);
        unsigned lock_ms = 0;
        for (unsigned i = 0; i < 2*fps; ++i) {
            const unsigned ms = i*1000/fps;
            const float t = (std::min)(1.f, float(i*30/fps) / 30.f);
            const float rel[] = {.18f - .23f*t, 0, .04f + .11f*t};
            const float angle = .20f + .54f*t;
            const float shaft[] = {std::sin(angle), std::cos(angle), 0};
            sample.sample_elvaan(ms, rel, shaft, delta);
            if (sample.locked) {
                lock_ms = ms;
                break;
            }
        }
        check(lock_ms >= 1200 && lock_ms <= 1300, "Duplicated 30 Hz animations settle using elapsed time");
    }

    int actor{}, part{}, mesh{};
    register_weapon_mesh(&actor, &part, &mesh);
    HolsteredCrossCache cache{};
    cache.has_x = true;
    check(!cache.use_delta(94) && !cache.use_delta(48) && cache.use_delta(96),
          "Elvaan does not replay the first transient pose during sheathing");
    cache.locked = true;
    check(cache.use_delta(94) && cache.use_delta(48), "Elvaan retains a settled cross during movement");
    store_sub_offhand_holstered_cache(&part, &mesh, cache);
    note_sub_offhand_engaged(&part, &mesh, 96);
    check(load_sub_offhand_holstered_cache(&part, &mesh, cache) && cache.locked,
          "Other rigs preserve their settled holster across combat");
    note_sub_offhand_engaged(&part, &mesh, 94);
    check(load_sub_offhand_holstered_cache(&part, &mesh, cache) && cache.locked,
          "Elvaan retains a good pose for an immediate run after combat");
    cache.locked = false;
    store_sub_offhand_holstered_cache(&part, &mesh, cache);
    note_sub_offhand_engaged(&part, &mesh, 48);
    check(load_sub_offhand_holstered_cache(&part, &mesh, cache) && !cache.has_x,
          "Elvaan discards a partial sample on combat entry");
    clear_weapon_meshes_for_actor(&actor);
}

inline void check_ranged_equipment()
{
    check_item_pages();
    check_mastery();
    check_elvaan_axes();
    check_bow_carry();
    check_bow_transforms();
    check_native_scroll_menu();
    check_support_scrolls();
    check_intercessor_spears();
    check_spellfletcher_rules();
    check_bladewheel_rules();
    check_flintlock_and_other_jobs();
    check_ranged_packet_tracking();
}
