#pragma once

#include "flintlock_slots.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace vanacore::soulspire::ranged_slots {

inline constexpr std::uint8_t kJobWhm = 3;
inline constexpr std::uint8_t kBranchIntercessor = 3;
inline constexpr std::uint8_t kJobThf = 6;
inline constexpr std::uint8_t kBranchPhantom = 3;
inline constexpr std::uint8_t kJobRng = 11;
inline constexpr std::uint8_t kJobCor = 17;
inline constexpr std::uint8_t kJobDnc = 19;

inline constexpr std::uint8_t kBranchFlintlock     = 1;
inline constexpr std::uint8_t kBranchBladewheel    = 2;
inline constexpr std::uint8_t kBranchSpellfletcher = 3;

inline constexpr std::uint8_t kMinSoulLevel = 10;

// These seven equipment IDs mirror eight::phantomGear on the server.
inline constexpr bool is_phantom(std::uint8_t job, std::uint8_t branch, std::uint8_t level) noexcept
{
    return job == kJobThf && branch == kBranchPhantom && level >= kMinSoulLevel;
}

inline constexpr bool is_phantom_bolt(std::uint16_t item) noexcept
{
    return item >= 18148 && item <= 18153;
}

inline constexpr bool is_phantom_gear(std::uint16_t item, std::uint32_t slot) noexcept
{
    return (slot == 1 && is_phantom_bolt(item)) || (slot == 2 && item == 17216);
}

inline constexpr std::uint32_t kJobMaskDnc = 1u << kJobDnc;

inline constexpr std::uint16_t kFocusTuningFork = 18798; // Auge Grip (Lv10 for Spellfletcher only)
inline constexpr std::uint16_t kFocusLens       = 18799; // Daduchos Grip (Lv10 for Spellfletcher only)
inline constexpr std::uint16_t kFocusSeal       = 18800; // Telopanos Grip (Lv10 for Spellfletcher only)

enum class SlotDecision : std::uint8_t {
    Unmanaged = 0,
    Deny      = 1,
    Allow     = 2,
};

enum class EquipOverride : std::uint8_t {
    None  = 0,
    Deny  = 1,
    Allow = 2,
};

enum class MenuFilterAction : std::uint8_t {
    Deny        = 0,
    Stock       = 1,
    AllowDirect = 2,
};

enum class CanEquipDecision : std::uint8_t {
    Fallthrough     = 0,
    Deny            = 1,
    Allow           = 2,
    CheckSourceSlot = 3,
};

struct CanEquipPlan {
    CanEquipDecision decision = CanEquipDecision::Fallthrough;
    std::uint32_t source_slot = 0;
};

struct LevelRule {
    std::uint16_t item_id;
    std::uint8_t level;
};

struct ScrollSpec {
    std::uint16_t item_id;
    const char* name;
    const char* element;
    bool support;
};

// Match valkyrie::canEquipPolearm on the server. Other jobs retain their
// native job masks and levels. Zero means the Soul grants no exception.
inline constexpr std::uint8_t intercessor_spear_level(std::uint8_t job, std::uint8_t branch,
                                                       std::uint8_t effective_level, std::uint16_t item) noexcept
{
    if (job != kJobWhm || branch != kBranchIntercessor || effective_level < kMinSoulLevel)
        return 0;
    switch (item) {
    case 16833: return kMinSoulLevel; // Bronze Spear
    case 16835: return 24; // Spear
    case 16836: return 36; // Halberd
    case 16839: return 57; // Partisan
    case 16842: return 65; // Golden Spear
    default: return 0;
    }
}

inline bool is_flintlock(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level) noexcept
{
    return job == kJobCor && branch == kBranchFlintlock && effective_level >= kMinSoulLevel;
}

inline bool is_spellfletcher(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level) noexcept
{
    return job == kJobRng && branch == kBranchSpellfletcher && effective_level >= kMinSoulLevel;
}

inline bool is_bladewheel(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level) noexcept
{
    return job == kJobDnc && branch == kBranchBladewheel && effective_level >= kMinSoulLevel;
}

inline bool is_ranged_rework_soul(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level) noexcept
{
    return is_flintlock(job, branch, effective_level) ||
           is_spellfletcher(job, branch, effective_level) ||
           is_bladewheel(job, branch, effective_level);
}

// RNG-eligible Archery bows (skill 25, native Ranged slot 2) matching server item metadata.
inline bool is_rng_bow(std::uint16_t item) noexcept
{
    static constexpr std::uint16_t bows[] = {
        17152, 17153, 17154, 17155, 17156, 17157, 17158, 17159, 17160, 17161, 17162, 17163,
        17164, 17165, 17166, 17167, 17170, 17172, 17173, 17174, 17175, 17176, 17177, 17178,
        17179, 17180, 17181, 17182, 17183, 17184, 17185, 17186, 17187, 17188, 17189, 17190,
        17191, 17192, 17193, 17194, 17195, 17196, 17197, 17198, 17199, 17200, 17201, 17202,
        17203, 17204, 17205, 17206, 17207, 17208, 17209, 17212, 17240, 17241, 18142, 18143,
        18144, 18145, 18344, 18345, 18346, 18347, 18348, 18349, 18650, 18664, 18678, 18682,
        18683, 18685, 18688, 18695, 18701, 18714, 18717, 18728, 18736, 18933, 18934, 18935,
        18936, 19187, 19188, 19215, 19216, 19222, 19263, 19264, 19387, 19388, 19389, 19390,
        19391, 19409, 19468, 19526, 19527, 19528, 19529, 19546, 19604, 19605, 19606, 19607,
        19644, 19702, 19703, 19704, 19705, 19730, 19733, 19734, 19737, 19738, 19759, 19784,
        19785, 19786, 19787, 19817, 19852, 19865, 19940, 19941, 19942, 19943, 21210, 21211,
        21212, 21213, 21214, 21215, 21216, 21217, 21218, 21219, 21220, 21221, 21222, 21223,
        21224, 21226, 21227, 21228, 21229, 21230, 21231, 21232, 21233, 21234, 21235, 21236,
        21237, 21238, 21239, 21240, 21241, 21242, 21243, 21244, 22107, 22108, 22109, 22110,
        22111, 22112, 22113, 22114, 22115, 22116, 22117, 22118, 22122, 22123, 22124, 22125,
        22126, 22127, 22128, 22129, 22130, 22131, 22132, 22133, 22145, 22146, 22151, 22155,
        22156, 22157, 22158, 22163, 22166, 22169, 22174, 22175, 22176,
    };
    return std::binary_search(std::begin(bows), std::end(bows), item);
}

// RNG-eligible Archery arrows (skill 25, native Ammo slot 3) matching server item metadata.
inline bool is_rng_arrow(std::uint16_t item) noexcept
{
    static constexpr std::uint16_t arrows[] = {
        17317, 17318, 17319, 17320, 17321, 17322, 17323, 17324, 17325, 17326, 17327, 17329,
        17330, 17331, 17332, 17333, 17334, 18154, 18155, 18156, 18157, 18158, 18159, 18178,
        18181, 18182, 18183, 18184, 18185, 18186, 18187, 18188, 18696, 18697, 18698, 18699,
        18700, 18730, 18738, 18740, 19182, 19193, 19195, 19800, 21295, 21297, 21298, 21299,
        21300, 21301, 21302, 21303, 21304, 21305, 21306, 21307, 21308, 21309, 21310, 22289,
        22293, 22309,
    };
    return std::binary_search(std::begin(arrows), std::end(arrows), item);
}

inline const char* spellfletcher_focus_kind(std::uint16_t item) noexcept
{
    switch (item) {
    case kFocusTuningFork: return "tuning_fork";
    case kFocusLens:       return "lens";
    case kFocusSeal:       return "seal";
    default:               return "";
    }
}

inline bool is_spellfletcher_focus(std::uint16_t item) noexcept
{
    return spellfletcher_focus_kind(item)[0] != '\0';
}

// Support pages can share an attunement. Only the exact inventory item
// identifies the effect, and no other tiers of these spells are equippable.
inline const ScrollSpec* spellfletcher_scroll(std::uint16_t item) noexcept
{
    static constexpr ScrollSpec scrolls[] = {
        {4752, "Fire",      "Fire",      false},
        {4757, "Blizzard",  "Ice",       false},
        {4762, "Aero",      "Wind",      false},
        {4767, "Stone",     "Earth",     false},
        {4772, "Thunder",   "Lightning", false},
        {4777, "Water",     "Water",     false},
        {4716, "Regen",     "Fire",      true},
        {4717, "Refresh",   "Ice",       true},
        {4665, "Haste",     "Wind",      true},
        {4651, "Protect",   "Earth",     true},
        {4656, "Shell",     "Lightning", true},
        {4609, "Cure",      "Water",     true},
        {4751, "Erase",     "Wind",      true},
        {4662, "Stoneskin", "Earth",     true},
    };
    for (const auto& s : scrolls) {
        if (s.item_id == item)
            return &s;
    }
    return nullptr;
}

inline const char* spellfletcher_scroll_element(std::uint16_t item) noexcept
{
    const auto* scroll = spellfletcher_scroll(item);
    return scroll ? scroll->element : "";
}

inline bool is_spellfletcher_scroll(std::uint16_t item) noexcept
{
    return spellfletcher_scroll(item) != nullptr;
}

// Bladewheel chakram catalog and required levels from modules/custom/sql/dnc_chakram_spec.sql.
// Returns 0 when item is not one of the 21 Bladewheel chakrams.
inline std::uint8_t bladewheel_chakram_level(std::uint16_t item) noexcept
{
    static constexpr LevelRule chakrams[] = {
        {17279, 57}, // Moonring Blade +1
        {17283, 40}, // Jr.Msk. Chakram
        {17284, 28}, // Chakram
        {17285, 57}, // Moonring Blade
        {17286, 68}, // Rising Sun
        {17289, 28}, // Chakram +1
        {17295, 68}, // Rising Sun +1
        {18134, 43}, // Jr.Msk.Chakram +1
        {18135, 43}, // Jr.Msk.Chakram +2
        {18171, 10}, // Platoon Disc
        {18231, 61}, // Death Chakram (DNC job override in dnc_chakram_spec.sql)
        {18245, 75}, // Aureole
        {18246, 10}, // Rogetsurin (Lv 10 override; retail Lv 15)
        {18692, 75}, // Mamoolbane (Lv 75 override; retail Lv 70)
        {18693, 75}, // Lamiabane (Lv 75 override; retail Lv 70)
        {18694, 75}, // Trollbane (Lv 75 override; retail Lv 70)
        {19203, 40}, // War Hoop
        {19261, 75}, // Jinx Discus (Lv 75 override; retail Lv 83)
        {19770, 75}, // Aliyat Chakram (Lv 75 override; retail Lv 95)
        {21340, 75}, // Halakaala (Lv 75 override; retail Lv 99)
        {21368, 75}, // Bestas Bane (Lv 75 override; retail Lv 99)
    };
    const auto it = std::lower_bound(
        std::begin(chakrams), std::end(chakrams), item,
        [](const LevelRule& row, std::uint16_t id) { return row.item_id < id; });
    return (it != std::end(chakrams) && it->item_id == item) ? it->level : 0u;
}

inline bool is_bladewheel_chakram(std::uint16_t item) noexcept
{
    return bladewheel_chakram_level(item) != 0u;
}

// Per-slot membership policy for active Soul level >= 10.
// Unmanaged leaves stock / soul-weapon-config.json rules untouched.
inline SlotDecision slot_decision(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                  std::uint32_t slot, std::uint16_t item) noexcept
{
    if (item == 0u || slot > 3u)
        return SlotDecision::Unmanaged;
    if (is_phantom(job, branch, effective_level)) {
        if (is_phantom_gear(item, slot)) return SlotDecision::Allow;
        if (is_phantom_bolt(item)) return SlotDecision::Deny;
    }
    if (is_spellfletcher(job, branch, effective_level)) {
        switch (slot) {
        case 0u: return is_rng_bow(item) ? SlotDecision::Allow : SlotDecision::Deny;
        case 1u: return is_spellfletcher_focus(item) ? SlotDecision::Allow : SlotDecision::Deny;
        case 2u: return is_spellfletcher_scroll(item) ? SlotDecision::Allow : SlotDecision::Deny;
        case 3u: return is_rng_arrow(item) ? SlotDecision::Allow : SlotDecision::Deny;
        default: return SlotDecision::Unmanaged;
        }
    }
    if (is_bladewheel(job, branch, effective_level)) {
        if (slot <= 1u)
            return is_bladewheel_chakram(item) ? SlotDecision::Allow : SlotDecision::Deny;
        if (slot == 2u)
            return SlotDecision::Deny;
        return SlotDecision::Unmanaged; // Optional stat Ammo remains unchanged.
    }
    return SlotDecision::Unmanaged;
}

// Native equipment source slot for items moved into another destination slot.
// Never returns a source slot for usable scrolls (which have no equipment slot).
inline int remapped_source_slot(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                std::uint16_t item, std::uint32_t destination) noexcept
{
    if (is_phantom(job, branch, effective_level) && destination == 1 && is_phantom_bolt(item))
        return 3;
    if (is_flintlock(job, branch, effective_level))
        return flintlock::source_slot(item, destination);
    if (is_spellfletcher(job, branch, effective_level)) {
        if (destination == 0u && is_rng_bow(item))
            return 2;
        return -1;
    }
    if (is_bladewheel(job, branch, effective_level)) {
        if (destination <= 1u && is_bladewheel_chakram(item))
            return 2;
        return -1;
    }
    return -1;
}

// True only for real usable inventory scrolls equipped directly into Spellfletcher Ranged (slot 2).
// Callers MUST NOT reinterpret these items as equipment structs or pass them to stock equipment checks.
inline bool is_direct_usable_equip(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                   std::uint16_t item, std::uint32_t destination) noexcept
{
    return destination == 2u && is_spellfletcher(job, branch, effective_level) && is_spellfletcher_scroll(item);
}

// Expected native equipment slot mask when a level/job override applies (0 if none).
inline std::uint16_t override_expected_native_slot_mask(std::uint8_t job, std::uint8_t branch,
                                                        std::uint8_t effective_level, std::uint16_t item,
                                                        std::uint32_t destination) noexcept
{
    if (is_phantom(job, branch, effective_level) && is_phantom_gear(item, destination))
        return is_phantom_bolt(item) ? 1u << 3 : 1u << 2;
    if (destination == 0u && intercessor_spear_level(job, branch, effective_level, item))
        return 1u; // Native Main only
    if (is_spellfletcher(job, branch, effective_level) && destination == 1u && is_spellfletcher_focus(item))
        return 1u << 1; // Native Sub grip
    if (is_bladewheel(job, branch, effective_level) && destination <= 1u && is_bladewheel_chakram(item))
        return 1u << 2; // Native Ranged chakram
    return 0u;
}

// Soul-scoped level/job eligibility override for genuine equipment items only.
inline EquipOverride equipment_level_job_override(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                                  std::uint16_t item, std::uint32_t destination) noexcept
{
    if (is_phantom(job, branch, effective_level) && is_phantom_gear(item, destination))
        return EquipOverride::Allow;
    if (const auto req = intercessor_spear_level(job, branch, effective_level, item))
        return destination == 0u && effective_level >= req ? EquipOverride::Allow : EquipOverride::Deny;
    if (is_spellfletcher(job, branch, effective_level) && destination == 1u && is_spellfletcher_focus(item))
        return EquipOverride::Allow; // 18798/18799/18800 are Lv10 for Spellfletcher only.
    if (is_bladewheel(job, branch, effective_level) && destination <= 1u) {
        const std::uint8_t req = bladewheel_chakram_level(item);
        if (req != 0u)
            return effective_level >= req ? EquipOverride::Allow : EquipOverride::Deny;
    }
    return EquipOverride::None;
}

// Item-level highlight eligibility (no selected slot) for native Equipment list text color.
// Handles usable Spellfletcher scrolls without ever touching equipment fields.
inline EquipOverride compare_eligibility_override(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                                  std::uint16_t item) noexcept
{
    if (is_phantom(job, branch, effective_level) && (is_phantom_bolt(item) || item == 17216))
        return EquipOverride::Allow;
    if (const auto req = intercessor_spear_level(job, branch, effective_level, item))
        return effective_level >= req ? EquipOverride::Allow : EquipOverride::Deny;
    if (is_spellfletcher(job, branch, effective_level)) {
        if (is_spellfletcher_scroll(item) || is_spellfletcher_focus(item))
            return EquipOverride::Allow;
    }
    if (is_bladewheel(job, branch, effective_level)) {
        const std::uint8_t req = bladewheel_chakram_level(item);
        if (req != 0u)
            return effective_level >= req ? EquipOverride::Allow : EquipOverride::Deny;
    }
    return EquipOverride::None;
}

// Tooltip level/job display override for equipment items only.
inline bool adjust_tooltip_display(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                   std::uint16_t item, unsigned& level, std::uint32_t& jobs) noexcept
{
    if (is_phantom(job, branch, effective_level) && (is_phantom_bolt(item) || item == 17216)) {
        level = std::min(level, unsigned{kMinSoulLevel});
        jobs |= 1u << kJobThf;
        return true;
    }
    if (const auto req = intercessor_spear_level(job, branch, effective_level, item)) {
        level = req;
        jobs |= 1u << kJobWhm;
        return true;
    }
    if (is_spellfletcher(job, branch, effective_level) && is_spellfletcher_focus(item)) {
        level = kMinSoulLevel;
        jobs = 1u << kJobRng;
        return true;
    }
    if (is_bladewheel(job, branch, effective_level)) {
        const std::uint8_t req = bladewheel_chakram_level(item);
        if (req != 0u) {
            level = req;
            jobs = kJobMaskDnc;
            return true;
        }
    }
    return false;
}

// Allows equipping a Sub item past stock 0x8B dual-wield / grip-requires-2H rejection.
inline bool allows_sub_weapon_equip(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                    std::uint16_t sub_item) noexcept
{
    if (is_phantom(job, branch, effective_level))
        return is_phantom_bolt(sub_item);
    if (is_flintlock(job, branch, effective_level))
        return flintlock::source_slot(sub_item, 1u) == 2;
    if (is_spellfletcher(job, branch, effective_level))
        return is_spellfletcher_focus(sub_item);
    if (is_bladewheel(job, branch, effective_level)) {
        const std::uint8_t req = bladewheel_chakram_level(sub_item);
        return req != 0u && effective_level >= req;
    }
    return false;
}

// Allows swapping Main past stock 0x99 main/sub conflict rejection while Sub is equipped.
inline bool allows_main_with_sub_equip(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                       std::uint16_t main_item, std::uint16_t sub_item, std::uint16_t main_skill = 0) noexcept
{
    if (is_phantom(job, branch, effective_level))
        return main_item && main_skill == 2 && is_phantom_bolt(sub_item); // Dagger
    if (is_flintlock(job, branch, effective_level))
        return flintlock::source_slot(main_item, 0u) == 2 && flintlock::source_slot(sub_item, 1u) == 2;
    if (is_spellfletcher(job, branch, effective_level))
        return is_rng_bow(main_item) && is_spellfletcher_focus(sub_item);
    if (is_bladewheel(job, branch, effective_level)) {
        const std::uint8_t mreq = bladewheel_chakram_level(main_item);
        const std::uint8_t sreq = bladewheel_chakram_level(sub_item);
        return mreq != 0u && sreq != 0u && effective_level >= mreq && effective_level >= sreq;
    }
    return false;
}

// Tri-state Equipment picker filter decision for thunk_sub_menu_filter.
// AllowDirect bypasses stock `[esi - 0x0C]` slot-mask reads so usable scrolls are never read as equipment.
inline MenuFilterAction classify_menu_candidate(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                                std::uint16_t item, std::uint32_t slot_mask,
                                                bool slot_allowed) noexcept
{
    if (!slot_allowed)
        return MenuFilterAction::Deny;
    if (slot_mask != 1u && slot_mask != 2u && slot_mask != 4u && slot_mask != 8u)
        return MenuFilterAction::Stock;
    const std::uint32_t slot = slot_mask == 1u ? 0u : slot_mask == 2u ? 1u : slot_mask == 4u ? 2u : 3u;
    if (is_direct_usable_equip(job, branch, effective_level, item, slot))
        return MenuFilterAction::AllowDirect;
    if (remapped_source_slot(job, branch, effective_level, item, slot) >= 0)
        return MenuFilterAction::AllowDirect;
    return MenuFilterAction::Stock;
}

// Pure decision plan for hook_can_equip_in_slot.
// Never requires or inspects equipment slot fields for usable Spellfletcher scrolls;
// always refuses equipment overrides/remaps if the parsed object lacks equipment slots.
inline CanEquipPlan plan_can_equip(std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level,
                                   std::uint16_t item, std::uint32_t equip_slot, bool slot_allowed,
                                   bool has_equipment_slots, std::uint16_t native_slots_mask) noexcept
{
    if (!slot_allowed)
        return {CanEquipDecision::Deny, 0u};
    if (is_direct_usable_equip(job, branch, effective_level, item, equip_slot))
        return {CanEquipDecision::Allow, 0u};
    const auto ov = equipment_level_job_override(job, branch, effective_level, item, equip_slot);
    if (ov == EquipOverride::Deny)
        return {CanEquipDecision::Deny, 0u};
    if (ov == EquipOverride::Allow) {
        const std::uint16_t expected = override_expected_native_slot_mask(job, branch, effective_level, item, equip_slot);
        return (has_equipment_slots && expected != 0u && (native_slots_mask & expected) != 0u)
            ? CanEquipPlan{CanEquipDecision::Allow, 0u}
            : CanEquipPlan{CanEquipDecision::Deny, 0u};
    }
    const int src = remapped_source_slot(job, branch, effective_level, item, equip_slot);
    if (src >= 0) {
        return has_equipment_slots
            ? CanEquipPlan{CanEquipDecision::CheckSourceSlot, static_cast<std::uint32_t>(src)}
            : CanEquipPlan{CanEquipDecision::Deny, 0u};
    }
    return {CanEquipDecision::Fallthrough, 0u};
}

} // namespace vanacore::soulspire::ranged_slots
