#pragma once

#include "equipment_state.hpp"
#include "item_pages.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace vanacore::soulspire::mastery {

constexpr std::uint8_t kProtocolVersion = 1u;
constexpr std::size_t kHeaderBytes = 16u;
constexpr std::size_t kMaxKeyLen = 48u;
constexpr std::size_t kCsvFieldCount = 35u;
constexpr std::size_t kWeaponKitCount = 4u;
constexpr std::size_t kSpellPairCount = 9u;
// Server refreshes SSMA independently every 10s; expire gracefully after 2.5 cycles.
constexpr std::uint64_t kFreshnessMs = 25000u;
constexpr std::uint16_t kTraitServerId = 250u;
constexpr std::uint16_t kTraitActionId = 1536u + kTraitServerId; // 1786
constexpr const char* kTraitDefaultName = "Soul Mastery";
constexpr std::size_t kPreviewLineMax = 34u;

enum class Kit : std::int8_t {
    None = -1,
    Berserker = 0,
    Wayfarer = 1,
    Conflux = 2,
    Opportunist = 3,
};

struct SoulInfo {
    std::uint8_t job;
    std::uint8_t branch;
    Kit kit;
    const char* key;
    const char* display;
};

inline constexpr std::array<SoulInfo, 5> kMasterySouls = {{
    {1u, 2u, Kit::Berserker, "berserker", "Berserker"},
    {2u, 3u, Kit::Wayfarer, "blackbelt", "Wayfarer"},
    {5u, 3u, Kit::Conflux, "scarletweaver", "Conflux"},
    {6u, 2u, Kit::Opportunist, "bandit", "Opportunist"},
    {4u, 1u, Kit::None, "astromancer", "Goetist"},
}};

inline std::string normalize_key(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z')
            out.push_back(static_cast<char>(c + ('a' - 'A')));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            out.push_back(static_cast<char>(c));
    }
    return out;
}

inline const SoulInfo* soul_from_pair(std::uint8_t job, std::uint8_t branch) noexcept
{
    for (const auto& info : kMasterySouls) {
        if (info.job == job && info.branch == branch)
            return &info;
    }
    return nullptr;
}

inline const SoulInfo* soul_from_key(std::string_view key)
{
    const std::string norm = normalize_key(key);
    if (norm.empty())
        return nullptr;
    for (const auto& info : kMasterySouls) {
        if (norm == info.key || norm == normalize_key(info.display))
            return &info;
    }
    return nullptr;
}

inline const SoulInfo* soul_from_kit(Kit kit) noexcept
{
    if (kit == Kit::None)
        return nullptr;
    for (const auto& info : kMasterySouls) {
        if (info.kit == kit)
            return &info;
    }
    return nullptr;
}

inline Kit kit_from_page_soul(std::string_view soul_name) noexcept
{
    if (soul_name == "Berserker") return Kit::Berserker;
    if (soul_name == "Wayfarer") return Kit::Wayfarer;
    if (soul_name == "Conflux") return Kit::Conflux;
    if (soul_name == "Opportunist") return Kit::Opportunist;
    return Kit::None;
}

inline bool is_mastery_soul(std::uint8_t job, std::uint8_t branch) noexcept
{
    return soul_from_pair(job, branch) != nullptr;
}

// Maps an active Soul's spell ID to its 0-based index in CSV fields 17..34 (9 pairs).
// Conflux (scarletweaver): 4 groups verified against eight_rdm_conflux.lua:
//   0: {144, 149, 154, 159, 164, 169} (100% tier-1 stitches)
//   1: {145} (165% Scarlet Spindle)
//   2: {165} (205% Violet Shuttle)
//   3: {156} (275% Tempest Loom)
// Goetist (astromancer): 9 groups verified against goetist_rules.lua & blm_astromancer_specs.lua:
//   0..3: Stages I..IV (reps 144, 145, 146, 147 across all 6 elements)
//   4:    Stage V (rep 204: 204, 206, 208, 210, 212, 214)
//   5..7: AoE I..III (reps 174, 175, 176 across all 6 elements)
//   8:    Finisher/Starfall/World Ender (rep 205: 205, 207, 209, 211, 213, 215, 218, 219)
inline int spell_group_index(std::uint8_t job, std::uint8_t branch, std::uint16_t spell_id) noexcept
{
    if (job == 5u && branch == 3u) {
        switch (spell_id) {
        case 144u: case 149u: case 154u: case 159u: case 164u: case 169u:
            return 0;
        case 145u:
            return 1;
        case 165u:
            return 2;
        case 156u:
            return 3;
        default:
            return -1;
        }
    }
    if (job == 4u && branch == 1u) {
        if (spell_id >= 144u && spell_id <= 173u) {
            const unsigned rel = static_cast<unsigned>(spell_id - 144u);
            const unsigned elem = rel / 5u;
            const unsigned tier = rel % 5u;
            if (elem < 6u && tier < 4u)
                return static_cast<int>(tier);
            return -1;
        }
        if (spell_id >= 174u && spell_id <= 203u) {
            const unsigned rel = static_cast<unsigned>(spell_id - 174u);
            const unsigned elem = rel / 5u;
            const unsigned tier = rel % 5u;
            if (elem < 6u && tier < 3u)
                return static_cast<int>(5u + tier);
            return -1;
        }
        if (spell_id >= 204u && spell_id <= 214u && (spell_id % 2u) == 0u)
            return 4;
        if ((spell_id >= 205u && spell_id <= 215u && (spell_id % 2u) == 1u) ||
            spell_id == 218u || spell_id == 219u)
            return 8;
        return -1;
    }
    return -1;
}

struct WeaponBonus {
    std::uint32_t melee = 0;
    std::uint32_t ws = 0;
};

struct SpellPower {
    std::uint32_t raw = 0;
    std::uint32_t total = 0;
};

struct Snapshot {
    bool valid = false;
    bool unlocked = false;
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    std::uint8_t effective_level = 0;
    std::string soul_key;
    std::array<WeaponBonus, kWeaponKitCount> kits{};
    std::uint16_t main_item_id = 0;
    std::uint16_t sub_item_id = 0;
    std::uint16_t main_weapon_dmg = 0;
    std::uint16_t sub_weapon_dmg = 0;
    bool active_kit_eligible = false;
    std::uint16_t natural_fist_dmg = 0;
    std::uint32_t reserved = 0;
    std::array<SpellPower, kSpellPairCount> spell_powers{};
    std::uint64_t updated_ms = 0;
};

struct Validation {
    bool level_job_valid = false;
    bool gear_valid = false;
};

inline bool is_valid_key_chars(std::string_view key) noexcept
{
    for (unsigned char c : key) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok)
            return false;
    }
    return true;
}

inline bool parse_u32_strict(std::string_view tok, std::uint32_t& out) noexcept
{
    if (tok.empty() || tok.size() > 10u)
        return false;
    for (unsigned char c : tok) {
        if (c < '0' || c > '9')
            return false;
    }
    std::uint32_t v = 0;
    const auto res = std::from_chars(tok.data(), tok.data() + tok.size(), v);
    if (res.ec != std::errc{} || res.ptr != tok.data() + tok.size())
        return false;
    out = v;
    return true;
}

inline bool parse_csv(std::string_view csv, Snapshot& out)
{
    if (csv.empty())
        return false;
    std::array<std::uint32_t, kCsvFieldCount> fields{};
    std::size_t idx = 0;
    std::size_t pos = 0;
    while (idx < kCsvFieldCount) {
        const std::size_t comma = csv.find(',', pos);
        const bool is_last = (idx + 1u == kCsvFieldCount);
        if (is_last && comma != std::string_view::npos)
            return false; // extra fields or trailing comma
        if (!is_last && comma == std::string_view::npos)
            return false; // too few fields
        const std::string_view tok = is_last ? csv.substr(pos) : csv.substr(pos, comma - pos);
        if (!parse_u32_strict(tok, fields[idx]))
            return false;
        ++idx;
        if (!is_last) {
            pos = comma + 1u;
            if (pos >= csv.size())
                return false;
        }
    }

    // Semantic bounds checks on all 35 zero-based fields.
    if (fields[0] < 1u || fields[0] > 99u) return false;    // effective level
    if (fields[1] > 3u) return false;                       // branch
    for (std::size_t i = 2u; i <= 9u; ++i) {
        if (fields[i] > 100000u) return false;              // melee/ws pairs
    }
    if (fields[10] > 65535u || fields[11] > 65535u) return false; // MAIN/SUB item IDs
    if (fields[12] > 65535u || fields[13] > 65535u) return false; // main/offhand DMG
    if (fields[14] > 1u) return false;                      // active kit eligible
    if (fields[15] > 65535u) return false;                  // natural fist DMG
    if (fields[16] > 1000000u) return false;                // reserved
    for (std::size_t p = 0; p < kSpellPairCount; ++p) {
        const std::uint32_t raw = fields[17u + p * 2u];
        const std::uint32_t total = fields[18u + p * 2u];
        if (raw > 100000u || total > 100000u || total < raw)
            return false;
    }

    out.effective_level = static_cast<std::uint8_t>(fields[0]);
    out.branch = static_cast<std::uint8_t>(fields[1]);
    for (std::size_t k = 0; k < kWeaponKitCount; ++k) {
        out.kits[k].melee = fields[2u + k * 2u];
        out.kits[k].ws = fields[3u + k * 2u];
    }
    out.main_item_id = static_cast<std::uint16_t>(fields[10]);
    out.sub_item_id = static_cast<std::uint16_t>(fields[11]);
    out.main_weapon_dmg = static_cast<std::uint16_t>(fields[12]);
    out.sub_weapon_dmg = static_cast<std::uint16_t>(fields[13]);
    out.active_kit_eligible = fields[14] == 1u;
    out.natural_fist_dmg = static_cast<std::uint16_t>(fields[15]);
    out.reserved = fields[16];
    for (std::size_t p = 0; p < kSpellPairCount; ++p) {
        out.spell_powers[p].raw = fields[17u + p * 2u];
        out.spell_powers[p].total = fields[18u + p * 2u];
    }
    return true;
}

// Parses an incoming 0x1FC SSMA binary frame.
// Layout matches OXHD/SSHD:
//   [4..7]="SSMA", [8]=1, [9]=unlocked, [10]=job, [11]=key_len, [12..13]=csv_len (LE),
//   [16..16+key_len)=soul_key, [16+key_len..16+key_len+csv_len)=CSV.
// Returns true for a valid SSMA frame (setting `cleared=true` when csv_len==0).
// Returns false if the frame is not SSMA or is malformed/out-of-range.
inline bool parse_packet(const std::uint8_t* data, std::size_t length, std::uint64_t now_ms,
                         Snapshot& out, bool& cleared)
{
    out = {};
    cleared = false;
    if (data == nullptr || length < kHeaderBytes || std::memcmp(data + 4, "SSMA", 4) != 0)
        return false;

    const std::uint8_t ver = data[8];
    const std::uint8_t unlocked = data[9];
    const std::uint8_t job = data[10];
    const std::uint8_t key_len = data[11];
    std::uint16_t csv_len = 0;
    std::memcpy(&csv_len, data + 12, sizeof(csv_len));

    if (ver != kProtocolVersion || unlocked > 1u || job > 22u || key_len > kMaxKeyLen)
        return false;
    const std::size_t csv_offset = kHeaderBytes + static_cast<std::size_t>(key_len);
    if (csv_offset > length || static_cast<std::size_t>(csv_len) > length - csv_offset)
        return false;

    const std::string_view raw_key(reinterpret_cast<const char*>(data + kHeaderBytes), key_len);
    if (!is_valid_key_chars(raw_key))
        return false;

    if (csv_len == 0u) {
        cleared = true;
        return true;
    }

    Snapshot parsed{};
    parsed.unlocked = unlocked == 1u;
    parsed.job = job;
    parsed.soul_key = normalize_key(raw_key);

    const std::string_view csv(reinterpret_cast<const char*>(data + csv_offset), csv_len);
    if (!parse_csv(csv, parsed))
        return false;

    if (parsed.unlocked) {
        if (parsed.job < 1u || parsed.job > 22u || parsed.branch < 1u || parsed.branch > 3u ||
            parsed.soul_key.empty())
            return false;
        if (soul_from_key(parsed.soul_key) != soul_from_pair(parsed.job, parsed.branch))
            return false;
    }

    parsed.updated_ms = now_ms;
    parsed.valid = true;
    out = std::move(parsed);
    return true;
}

inline Validation validate(
    const Snapshot& snap,
    std::uint64_t now_ms,
    std::uint8_t live_job,
    std::uint8_t live_branch,
    std::uint8_t live_level,
    bool live_known,
    bool confirmed_empty_soul,
    std::string_view expected_active_key,
    bool snap_key_in_registry,
    std::uint8_t reg_snap_job,
    std::uint8_t reg_snap_branch,
    bool observed_equipment,
    const EquippedSlotSnapshot& main_slot,
    const EquippedSlotSnapshot& sub_slot)
{
    Validation res{};
    if (!snap.valid)
        return res;
    if (now_ms < snap.updated_ms || (now_ms - snap.updated_ms) > kFreshnessMs)
        return res;
    if (snap.effective_level < 1u || snap.effective_level > 99u)
        return res;
    if (live_level > 0u && snap.effective_level != live_level)
        return res;
    if (live_job > 0u && snap.job != live_job)
        return res;
    if (confirmed_empty_soul && (snap.unlocked || snap.branch != 0u))
        return res;

    if (snap.unlocked) {
        if (snap.job < 1u || snap.job > 22u || snap.branch < 1u || snap.branch > 3u || snap.soul_key.empty())
            return res;
        if (snap_key_in_registry && (reg_snap_job != snap.job || reg_snap_branch != snap.branch))
            return res;
        if (soul_from_key(snap.soul_key) != soul_from_pair(snap.job, snap.branch))
            return res;
    }

    if (live_known) {
        if (live_branch == 0u) {
            if (snap.unlocked || snap.branch != 0u)
                return res;
        } else {
            if (snap.unlocked) {
                if (snap.branch != live_branch)
                    return res;
                if (!expected_active_key.empty()) {
                    const std::string exp_norm = normalize_key(expected_active_key);
                    if (!exp_norm.empty() && snap.soul_key != exp_norm) {
                        const auto* a = soul_from_key(snap.soul_key);
                        const auto* b = soul_from_key(exp_norm);
                        if (!a || a != b)
                            return res;
                    }
                }
            } else {
                // An active Soul at Lv.10+ must not be represented by a stale unlocked=0 snapshot.
                if (snap.effective_level >= 10u)
                    return res;
                if (snap.branch != 0u && snap.branch != live_branch)
                    return res;
            }
        }
    }

    res.level_job_valid = true;

    if (!observed_equipment)
        return res;
    if ((main_slot.equipped && main_slot.item_id == 0u) ||
        (sub_slot.equipped && sub_slot.item_id == 0u))
        return res;
    const std::uint16_t live_main = main_slot.equipped ? main_slot.item_id : 0u;
    const std::uint16_t live_sub = sub_slot.equipped ? sub_slot.item_id : 0u;
    if (live_main != snap.main_item_id || live_sub != snap.sub_item_id)
        return res;

    res.gear_valid = true;
    return res;
}

inline std::string bound_help_text(std::string_view full, std::size_t max_chars)
{
    if (full.empty() || max_chars < 16u || full.size() <= max_chars)
        return std::string(full);
    std::size_t cut = max_chars - 3u;
    std::size_t word_cut = cut;
    while (word_cut > max_chars / 2u && full[word_cut] != ' ')
        --word_cut;
    if (word_cut > max_chars / 2u)
        cut = word_cut;
    while (cut > 0u && full[cut - 1u] == ' ')
        --cut;
    std::string out(full.substr(0, cut));
    out.append("...");
    return out;
}

inline std::string format_item_preview(
    const item_pages::Page& page,
    const item_pages::Selection& selection,
    const Snapshot& snap,
    const Validation& val,
    std::uint8_t live_level,
    const EquippedSlotSnapshot& main_slot,
    const EquippedSlotSnapshot& sub_slot)
{
    if (page.damage == -1 || std::string_view(page.slot) != "Main")
        return {};
    const Kit kit = kit_from_page_soul(page.soul ? page.soul : "");
    const SoulInfo* info = soul_from_kit(kit);
    if (!info)
        return {};

    if (!val.level_job_valid) {
        if (live_level > 0u && live_level < 10u)
            return "Mastery unlocks at Lv.10.";
        return "Mastery syncing with server...";
    }

    if (snap.effective_level < 10u)
        return "Preview: unlocks at Lv.10.";

    const auto& bonus = snap.kits[static_cast<std::size_t>(kit)];
    if (bonus.melee == 0u && bonus.ws == 0u)
        return "Mastery syncing with server...";

    const bool same_soul = snap.unlocked && snap.job == info->job && snap.branch == info->branch;
    const bool in_main = selection.index != 0u && main_slot.equipped &&
                         main_slot.bag == selection.bag && main_slot.inv_slot == selection.index &&
                         main_slot.item_id == page.item;
    const bool in_sub = selection.index != 0u && sub_slot.equipped &&
                        sub_slot.bag == selection.bag && sub_slot.inv_slot == selection.index &&
                        sub_slot.item_id == page.item;

    char line1[64]{}, line2[64]{}, line3[64]{};
    // Negative ratings have no reliable unsigned total. Still distinguish an
    // equipped copy from an unequipped one, even during gear changes.
    if (page.damage < 0) {
        const auto level = static_cast<unsigned>(snap.effective_level);
        if (!val.gear_valid)
            std::snprintf(line1, sizeof(line1), "Syncing gear (Lv.%u preview)", level);
        else if (same_soul && (in_main || in_sub))
            std::snprintf(line1, sizeof(line1), "Equipped (%s) - %s Lv.%u",
                          in_main ? "Main" : "Sub", snap.active_kit_eligible ? "Active" : "Inactive", level);
        else
            std::snprintf(line1, sizeof(line1), "Lv.%u preview", level);
        std::snprintf(line2, sizeof(line2), "Melee +%u, WS +%u", bonus.melee, bonus.ws);
        return std::string(line1) + "\n" + line2;
    }
    const auto item_dmg = static_cast<std::uint32_t>(page.damage);

    if (!val.gear_valid) {
        std::snprintf(line1, sizeof(line1), "Syncing gear (Lv.%u preview)", static_cast<unsigned>(snap.effective_level));
        if (kit == Kit::Wayfarer) {
            std::snprintf(line2, sizeof(line2), "Mastery: +%u melee, +%u WS", bonus.melee, bonus.ws);
            return std::string(line1) + "\n" + line2;
        }
        std::snprintf(line2, sizeof(line2), "Melee: %u + %u = %u base", item_dmg, bonus.melee, item_dmg + bonus.melee);
        std::snprintf(line3, sizeof(line3), "WS alt: %u + %u = %u base", item_dmg, bonus.ws, item_dmg + bonus.ws);
        return std::string(line1) + "\n" + line2 + "\n" + line3;
    }

    if (same_soul && (in_main || in_sub)) {
        const char* hand = in_main ? "Main" : "Sub";
        // The packet reports getWeaponDmg() and natural fist DMG separately.
        // Both native punches and hand-to-hand techniques start with their sum.
        std::uint32_t weapon_dmg = in_main ? snap.main_weapon_dmg : snap.sub_weapon_dmg;
        const bool has_exact_dmg = kit != Kit::Wayfarer || snap.natural_fist_dmg != 0;
        if (kit == Kit::Wayfarer)
            weapon_dmg += snap.natural_fist_dmg;

        if (snap.active_kit_eligible) {
            std::snprintf(line1, sizeof(line1), "Equipped (%s) - Active Lv.%u",
                          hand, static_cast<unsigned>(snap.effective_level));
            if (has_exact_dmg) {
                std::snprintf(line2, sizeof(line2), "Melee: %u + %u = %u base",
                              weapon_dmg, bonus.melee, weapon_dmg + bonus.melee);
                if (in_sub && kit == Kit::Berserker)
                    std::snprintf(line3, sizeof(line3), "WS uses Main (+%u alt)", bonus.ws);
                else
                    std::snprintf(line3, sizeof(line3), "WS alt: %u + %u = %u base",
                                  weapon_dmg, bonus.ws, weapon_dmg + bonus.ws);
            } else {
                std::snprintf(line2, sizeof(line2), "Melee: +%u (+item %u + fist)", bonus.melee, item_dmg);
                std::snprintf(line3, sizeof(line3), "WS alt: +%u (+item %u + fist)", bonus.ws, item_dmg);
            }
            return std::string(line1) + "\n" + line2 + "\n" + line3;
        }

        std::snprintf(line1, sizeof(line1), "Equipped (%s) - Inactive", hand);
        if (has_exact_dmg) {
            std::snprintf(line2, sizeof(line2), "If active: %u + %u = %u",
                          weapon_dmg, bonus.melee, weapon_dmg + bonus.melee);
            std::snprintf(line3, sizeof(line3), "WS alt: %u + %u = %u",
                          weapon_dmg, bonus.ws, weapon_dmg + bonus.ws);
        } else {
            std::snprintf(line2, sizeof(line2), "If active: +%u (+item %u)", bonus.melee, item_dmg);
            std::snprintf(line3, sizeof(line3), "WS alt: +%u (+item %u)", bonus.ws, item_dmg);
        }
        return std::string(line1) + "\n" + line2 + "\n" + line3;
    }

    // Preview mode (unequipped copy, shop/AH/Check, or browsing on another Soul/job).
    if (page.level > snap.effective_level) {
        std::snprintf(line1, sizeof(line1), "Preview at Lv.%u (item Lv.%u)",
                      static_cast<unsigned>(snap.effective_level), page.level);
    } else if (same_soul) {
        std::snprintf(line1, sizeof(line1), "Preview (not equipped) Lv.%u",
                      static_cast<unsigned>(snap.effective_level));
    } else {
        std::snprintf(line1, sizeof(line1), "Preview (other Soul) Lv.%u",
                      static_cast<unsigned>(snap.effective_level));
    }

    if (kit == Kit::Wayfarer) {
        if (snap.job == info->job && snap.natural_fist_dmg > 0u) {
            const std::uint32_t fist_total = static_cast<std::uint32_t>(snap.natural_fist_dmg) + item_dmg;
            std::snprintf(line2, sizeof(line2), "Melee: %u + %u = %u base",
                          fist_total, bonus.melee, fist_total + bonus.melee);
            std::snprintf(line3, sizeof(line3), "WS alt: %u + %u = %u base",
                          fist_total, bonus.ws, fist_total + bonus.ws);
        } else {
            std::snprintf(line2, sizeof(line2), "Melee: +%u (+item %u + fist)", bonus.melee, item_dmg);
            std::snprintf(line3, sizeof(line3), "WS alt: +%u (+item %u + fist)", bonus.ws, item_dmg);
        }
        return std::string(line1) + "\n" + line2 + "\n" + line3;
    }

    std::snprintf(line2, sizeof(line2), "Melee: %u + %u = %u base", item_dmg, bonus.melee, item_dmg + bonus.melee);
    std::snprintf(line3, sizeof(line3), "WS alt: %u + %u = %u base", item_dmg, bonus.ws, item_dmg + bonus.ws);
    return std::string(line1) + "\n" + line2 + "\n" + line3;
}

inline std::string format_trait_help(
    std::uint8_t active_job,
    std::uint8_t active_branch,
    std::uint8_t active_level,
    bool active_known,
    const Snapshot& snap,
    const Validation& val,
    std::string_view base_desc,
    std::size_t max_chars)
{
    if (!active_known || active_level < 10u)
        return {};
    const SoulInfo* info = soul_from_pair(active_job, active_branch);
    if (!info)
        return {};

    if (!val.level_job_valid || !snap.unlocked || snap.effective_level < 10u) {
        if (!base_desc.empty())
            return bound_help_text(base_desc, max_chars);
        return bound_help_text("Soul Mastery: raises active Soul weapon or spell base power (syncing).", max_chars);
    }

    char buf[192]{};
    const unsigned lv = snap.effective_level;

    // Goetist (astromancer): existing elemental spell base power, independent of weapon gear.
    if (info->job == 4u && info->branch == 1u) {
        const std::uint32_t s1 = snap.spell_powers[0].total;
        const std::uint32_t s4 = snap.spell_powers[3].total;
        const std::uint32_t s5 = snap.spell_powers[4].total;
        const std::uint32_t a1 = snap.spell_powers[5].total;
        const std::uint32_t a3 = snap.spell_powers[7].total;
        const std::uint32_t fin = snap.spell_powers[8].total;
        if (s1 > 0u && fin > 0u) {
            if (lv >= 30u && s5 > 0u && a1 > 0u && a3 > 0u) {
                std::snprintf(buf, sizeof(buf),
                              "Goetist base power Lv.%u: Stage I-V %u-%u, AoE %u-%u, Finisher %u.",
                              lv, s1, s5, a1, a3, fin);
            } else if (s4 > 0u && a1 > 0u && a3 > 0u) {
                std::snprintf(buf, sizeof(buf),
                              "Goetist base power Lv.%u: Stage I-IV %u-%u, AoE %u-%u, Finisher %u.",
                              lv, s1, s4, a1, a3, fin);
            } else {
                std::snprintf(buf, sizeof(buf),
                              "Goetist base power Lv.%u: Stage I %u, Finisher %u.", lv, s1, fin);
            }
            return bound_help_text(buf, max_chars);
        }
        if (!base_desc.empty())
            return bound_help_text(base_desc, max_chars);
        return bound_help_text("Goetist Soul Mastery: scales elemental spell base power with level.", max_chars);
    }

    const auto& bonus = snap.kits[static_cast<std::size_t>(info->kit)];
    if (bonus.melee == 0u && bonus.ws == 0u) {
        if (!base_desc.empty())
            return bound_help_text(base_desc, max_chars);
        return bound_help_text("Soul Mastery: syncing with server.", max_chars);
    }

    if (info->kit == Kit::Berserker) {
        if (!val.gear_valid) {
            std::snprintf(buf, sizeof(buf), "Great Axe mastery Lv.%u: +%u melee, +%u WS DMG (syncing gear).",
                          lv, bonus.melee, bonus.ws);
        } else if (snap.active_kit_eligible) {
            std::snprintf(buf, sizeof(buf), "Great Axe mastery Lv.%u: +%u melee, +%u WS DMG (replaces melee). Active.",
                          lv, bonus.melee, bonus.ws);
        } else {
            std::snprintf(buf, sizeof(buf), "Great Axe mastery Lv.%u: +%u melee, +%u WS DMG. Inactive (equip Great Axe).",
                          lv, bonus.melee, bonus.ws);
        }
    } else if (info->kit == Kit::Wayfarer) {
        if (!val.gear_valid) {
            std::snprintf(buf, sizeof(buf), "Fist mastery Lv.%u: +%u melee, +%u WS DMG (syncing gear).",
                          lv, bonus.melee, bonus.ws);
        } else if (snap.active_kit_eligible) {
            if (snap.job == info->job && snap.natural_fist_dmg > 0u) {
                std::snprintf(buf, sizeof(buf), "Fist mastery Lv.%u: +%u melee, +%u WS DMG (replaces melee). Active (fist %u).",
                              lv, bonus.melee, bonus.ws, static_cast<unsigned>(snap.natural_fist_dmg));
            } else {
                std::snprintf(buf, sizeof(buf), "Fist mastery Lv.%u: +%u melee, +%u WS DMG (replaces melee). Active.",
                              lv, bonus.melee, bonus.ws);
            }
        } else {
            std::snprintf(buf, sizeof(buf), "Fist mastery Lv.%u: +%u melee, +%u WS DMG. Inactive (fists, empty Sub).",
                          lv, bonus.melee, bonus.ws);
        }
    } else if (info->kit == Kit::Conflux) {
        const std::uint32_t sp_bonus = (snap.spell_powers[0].total > snap.spell_powers[0].raw)
            ? (snap.spell_powers[0].total - snap.spell_powers[0].raw)
            : 0u;
        if (!val.gear_valid) {
            std::snprintf(buf, sizeof(buf), "Sword mastery Lv.%u: +%u melee, +%u WS DMG, stitch bonus (syncing).",
                          lv, bonus.melee, bonus.ws);
        } else if (snap.active_kit_eligible) {
            if (sp_bonus > 0u) {
                std::snprintf(buf, sizeof(buf), "Sword mastery Lv.%u: +%u melee, +%u WS DMG, +%u stitch power. Active.",
                              lv, bonus.melee, bonus.ws, sp_bonus);
            } else {
                std::snprintf(buf, sizeof(buf), "Sword mastery Lv.%u: +%u melee, +%u WS DMG, raises stitch power. Active.",
                              lv, bonus.melee, bonus.ws);
            }
        } else {
            std::snprintf(buf, sizeof(buf), "Sword mastery Lv.%u: +%u melee, +%u WS DMG, stitch bonus. Equip sword.",
                          lv, bonus.melee, bonus.ws);
        }
    } else if (info->kit == Kit::Opportunist) {
        if (!val.gear_valid) {
            std::snprintf(buf, sizeof(buf), "Dagger mastery Lv.%u: +%u melee, +%u WS DMG (syncing gear).",
                          lv, bonus.melee, bonus.ws);
        } else if (snap.active_kit_eligible) {
            std::snprintf(buf, sizeof(buf), "Dagger mastery Lv.%u: +%u melee, +%u WS DMG (replaces melee). Active.",
                          lv, bonus.melee, bonus.ws);
        } else {
            std::snprintf(buf, sizeof(buf), "Dagger mastery Lv.%u: +%u melee, +%u WS DMG. Inactive (equip 2 daggers).",
                          lv, bonus.melee, bonus.ws);
        }
    }
    return bound_help_text(buf, max_chars);
}

inline std::string format_spell_help(
    std::uint8_t active_job,
    std::uint8_t active_branch,
    std::uint8_t active_level,
    bool active_known,
    std::uint16_t spell_id,
    const Snapshot& snap,
    const Validation& val,
    std::string_view base_desc,
    std::size_t max_chars)
{
    if (!active_known || active_level < 10u)
        return {};
    const int group = spell_group_index(active_job, active_branch, spell_id);
    if (group < 0 || static_cast<std::size_t>(group) >= kSpellPairCount)
        return {};
    if (!val.level_job_valid || !snap.unlocked || snap.effective_level < 10u)
        return {};

    // Conflux spell mastery depends on equipping a Sword in Main; require confirmed gear sync.
    const bool is_goetist = (active_job == 4u && active_branch == 1u);
    if (!is_goetist && !val.gear_valid)
        return {};

    const auto& pair = snap.spell_powers[static_cast<std::size_t>(group)];
    if (pair.total == 0u && pair.raw == 0u)
        return {};

    char suffix[64]{};
    if (is_goetist) {
        // Goetist retains its existing base spell power without an added mastery bonus term.
        const std::uint32_t power = pair.total > 0u ? pair.total : pair.raw;
        std::snprintf(suffix, sizeof(suffix), "Base power %u.", power);
    } else if (snap.active_kit_eligible && pair.total > pair.raw) {
        const std::uint32_t bonus = pair.total - pair.raw;
        std::snprintf(suffix, sizeof(suffix), "Power %u + %u = %u.", pair.raw, bonus, pair.total);
    } else if (pair.raw > 0u) {
        std::snprintf(suffix, sizeof(suffix), "Base power %u.", pair.raw);
    } else {
        return {};
    }

    const std::string_view suffix_sv(suffix);
    if (base_desc.empty())
        return {}; // Defer to the original DAT description when no replacement text is loaded.
    if (base_desc.size() + 1u + suffix_sv.size() <= max_chars)
        return std::string(base_desc) + " " + std::string(suffix_sv);
    if (max_chars > suffix_sv.size() + 16u) {
        const std::string trimmed = bound_help_text(base_desc, max_chars - suffix_sv.size() - 1u);
        return trimmed + " " + std::string(suffix_sv);
    }
    return bound_help_text(suffix_sv, max_chars);
}

} // namespace vanacore::soulspire::mastery
