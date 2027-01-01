#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "active_soul.hpp"
#include "equipment_state.hpp"
#include "mastery.hpp"

// SoulspireXI VanaCore-Native Soul State Engine (CLIENT-MODERN-001, Phase A+B).
//
// Authoritative in-process state shared across VanaCore's native packet lifecycle,
// signature-validated game hooks, the `vana.soulspire` Lua API, and Client Sentinel
// diagnostics. Never duplicates registry definitions: loads existing authoritative
// `soul-identities.json` and `soul-weapon-config.json` from the client install.
namespace vanacore::soulspire {

constexpr std::uint32_t kNativeApiVersion = 2;

// Native capability bitmask (compatible with Soulspire Core & server capability sync).
constexpr std::uint32_t kCapEquipSoulName        = 1u << 0;
constexpr std::uint32_t kCapSearchSoulLabels     = 1u << 1;
constexpr std::uint32_t kCapMagicNames           = 1u << 2;
constexpr std::uint32_t kCapMagicDescs           = 1u << 3;
constexpr std::uint32_t kCapMagicTarget          = 1u << 4;
constexpr std::uint32_t kCapMagicIcons           = 1u << 5;
constexpr std::uint32_t kCapAbilityNames         = 1u << 6;
constexpr std::uint32_t kCapAbilityDescs         = 1u << 7;
constexpr std::uint32_t kCapAbilityTarget        = 1u << 8;
constexpr std::uint32_t kCapAbilityIcons         = 1u << 9;
constexpr std::uint32_t kCapMagicVisibility      = 1u << 10;
constexpr std::uint32_t kCapAbilityVisibility    = 1u << 11;
constexpr std::uint32_t kCapSpellEligibility     = 1u << 12;
constexpr std::uint32_t kCapSubWeaponRules       = 1u << 13;
constexpr std::uint32_t kCapSub2HRules           = 1u << 14;
constexpr std::uint32_t kCapDatVirtualization    = 1u << 15;
constexpr std::uint32_t kCapCommandsMenuEntry    = 1u << 16;
constexpr std::uint32_t kCapWeaponModelResolve   = 1u << 17;
constexpr std::uint32_t kCapWeaponOffhandBone    = 1u << 18;
constexpr std::uint32_t kCapVanaCoreNative       = 1u << 19;
constexpr std::uint32_t kCapNativeTextures       = 1u << 20;
constexpr std::uint32_t kCapNativeInputOwnership = 1u << 21;

enum class ActionKind : std::uint32_t {
    Spell       = 1,
    Ability     = 2,
    WeaponSkill = 3,
};

enum class VisibilityRuleAction : std::uint8_t {
    Hide = 0,
    Show = 1,
};

enum class VisibilityDecision : std::uint8_t {
    Unmanaged = 0,
    Hide      = 1,
    Show      = 2,
};

enum class WeaponRuleMode : std::uint8_t {
    Dual1H        = 1,
    Dual2H        = 2,
    TwoHandShield = 3,
};

struct SoulIdentityEntry {
    bool present = false;
    std::string key;
    std::string name;
    std::string abbr;
};

// QA-SOUL-COMPANIONS-001: Native Trust Magic spell range repurposed for Soul Companions.
// Spells 896..961 map 1:1 to the 66 canonical Souls; 962..1023 (incl. 1018 Iroha II, 1019 Shantotto II) are legacy Trusts (always hidden).
constexpr std::uint16_t kTrustSpellBaseId     = 896;
constexpr std::uint16_t kTrustSpellLastSoulId = 961;
constexpr std::uint16_t kTrustSpellMaxId      = 1023;

// Ephemeral Soul Echo PC-range UniqueNo bounds (matches server Patch 0082 `kCompanionCharIdBase = 0x00F00001u`).
constexpr std::uint32_t kEchoEntityIdMin = 0x00F00001u;
constexpr std::uint32_t kEchoEntityIdMax = 0x00FFFFFFu;
constexpr const char* kNeutralEchoIconAsset = "assets/crystals/echo_neutral.png";

inline bool is_echo_entity_id(std::uint32_t entity_id) noexcept
{
    return entity_id >= kEchoEntityIdMin && entity_id <= kEchoEntityIdMax;
}

struct CompanionSpellEntry {
    std::uint16_t spell_id = 0;
    std::uint8_t job_id = 0;
    std::uint8_t branch_id = 0;
    std::uint16_t icon_id = 0xFFFFu;
    std::uint16_t icon_id_v2 = 0xFFFFu;
    std::string soul_id;
    std::string canonical_key;
    std::string internal_key;
    std::string abbreviation;
    std::string icon_asset;
    std::string name;
    std::string description;
};

struct ActiveEchoIdentity {
    std::uint32_t entity_id = 0;
    std::string soul_key;
    std::string abbr;
    std::string name;
    std::string icon_asset;
};

// SOUL-SPELL-001: Universal registry-driven Dynamic Spellbook metadata & live runtime state.
struct DynamicSpellEntry {
    std::uint16_t spell_id = 0;
    std::uint8_t job_id = 0;
    std::uint8_t branch_id = 0;
    std::uint8_t unlock_level = 1;
    std::uint16_t client_magic_type = 2;    // 2 = Black Magic
    std::uint16_t client_element = 7;       // 7 = Dark
    std::uint16_t client_valid_targets = 1; // 0x01=Self, 0x05=Self/Party, 0x20=Enemy
    std::uint16_t server_skill = 37;        // 37 = Dark Magic
    std::uint16_t mp_cost = 0;
    std::uint16_t icon_source = 0; // Native spell whose icon pair matches this effect.
    std::uint8_t client_cast_qsec = 4;
    std::uint8_t client_recast_qsec = 32;
    std::string soul_key;
    std::string name;
    std::string description;
};

struct DynamicSpellbookRuntime {
    bool active = false;
    bool replace_base = false;
    bool replace_base_abilities = false;
    std::string soul_key;
    std::uint8_t level = 0;
    std::string pet_type;
    bool pet_alive = false;
    bool pet_defeated = false;
    bool pet_owned = false;
    std::uint16_t weapon_skill = 0;
    std::string stance;
    std::vector<std::uint16_t> allowed_spells;
    std::vector<std::uint16_t> allowed_abilities;
};

struct ActionRecord {
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    ActionKind kind = ActionKind::Spell;
    std::uint16_t action_id = 0;
    std::uint16_t icon_id = 0xFFFFu;
    std::uint16_t icon_id_v2 = 0xFFFFu;
    std::string name;
    std::string description;
};

// Older Testing data can still carry the original mid-band requirements.
// Only apply this to positive action grants, never equipment or hide rules.
inline constexpr unsigned kit_unlock(unsigned required) noexcept
{
    return required >= 10 && required < 75 ? required - required % 10 : required;
}

struct VisibilityRecord {
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    ActionKind kind = ActionKind::Spell;
    std::uint16_t action_id = 0;
    std::uint8_t min_effective_level = 1;
    VisibilityRuleAction action = VisibilityRuleAction::Show;
};

struct WeaponRuleRecord {
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    std::uint8_t min_effective_level = 10;
    WeaponRuleMode mode = WeaponRuleMode::Dual1H;
    std::uint32_t main_skill_mask = 0;
    std::uint32_t sub_skill_mask = 0;
    std::uint16_t main_item_id = 0;
    std::uint16_t sub_item_id = 0;
};

struct AppearanceMaskRecord {
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    bool hide_main = false;
    bool hide_sub = false;
};

struct RangedOnlyRecord {
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    bool firearm_only = false;
    bool auto_facing = false;
};

struct PeerSoulRecord {
    std::uint32_t actor_id = 0;
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    std::uint8_t effective_level = 0;
    std::uint64_t updated_ms = 0;
};

// Exact vanilla FFXiMain.dll (0xD3CB2..0xD3CF1) Sub-slot shield model ranges.
// Shields must ALWAYS resolve from the Sub-slot FTABLE namespace (slot 7).
inline bool is_vanilla_shield_model_id(std::uint16_t model_id) noexcept
{
    return (model_id <= 0x003Fu) ||
           (model_id >= 0x0075u && model_id <= 0x008Fu) ||
           (model_id >= 0x01D7u && model_id <= 0x01FFu) ||
           (model_id >= 0x0280u && model_id <= 0x02BFu) ||
           (model_id >= 0x049Cu && model_id <= 0x04ABu);
}

struct HudSnapshot {
    std::string soul_key;
    std::unordered_map<std::string, std::string> kv;
    std::uint64_t updated_ms = 0;
    std::uint32_t packet_count = 0;
    std::uint32_t boost_packet_count = 0;
    std::string last_boost_payload;
};

struct MobStatusSnapshot {
    std::uint32_t server_id = 0;
    std::string payload;
    std::uint64_t updated_ms = 0;
    std::uint32_t packet_count = 0;
};

struct HookStatus {
    std::string id;
    std::string group;
    std::string owner;       // "soulspire", "vanacore_shared", "vanacore_api"
    std::string disposition; // "migrated", "replaced", "retired", "pending"
    std::uint32_t rva = 0;
    bool installed = false;
    std::uint32_t hit_count = 0;
    std::string detail;
};

struct DiagnosticsSnapshot {
    bool enabled = false;
    std::uint32_t api_version = kNativeApiVersion;
    std::uint32_t capabilities = 0;
    std::uint32_t hooks_installed = 0;
    std::uint32_t hooks_total = 0;
    std::uint32_t registry_soul_count = 0;
    std::string registry_hash;
    std::string registry_source;
    std::string weapon_config_hash;
    std::uint32_t action_count = 0;
    std::uint32_t action_generation = 0;
    std::uint32_t action_row_limit = 16;
    std::uint32_t visibility_count = 0;
    std::uint32_t weapon_rule_count = 0;
    std::uint32_t packets_1ff = 0;
    std::uint32_t packets_1fc = 0;
    std::uint32_t packets_1fd = 0;
    std::uint32_t packets_1fe = 0;
    std::uint32_t packets_oxhud = 0;
    std::uint32_t packets_oxmob = 0;
    std::uint32_t packets_oxtal = 0;
    std::uint32_t suppressed_chat_frames = 0;
    ActiveSoul active_soul;
    std::vector<HookStatus> hooks;
};

// Pure text helpers (tested in VanaCore.SettingsTest).
std::string sanitize_ascii(std::string_view src, std::size_t max_len);
std::string compact_action_row_name(std::string_view full, std::size_t max_chars);
std::string format_action_description(std::string_view full, std::size_t max_chars);

// Some skeletons need the entire axe rotated about a point on the torso.
// All of the mesh's bones share this pivot and signed opening angle.
struct BackCrossPivot {
    float center[3]{};
    float radians = 0.f;
};

// Computes a proper rigid-body (det = +1) crossed-back holstered sub-weapon 4x4 row-major
// D3D8 matrix using a non-swiveling character basis `basis_mat` (root bone b0; verified across
// all 7 playable race skeletons: row0=+Right, row1=+Down, row2=+Back) and torso centerline
// `origin_t` (SK2 tag 0x01 spine translation, or `basis_mat + 12` if null).
// Rotates all 3 weapon basis rows in-plane around the character's Back normal `k = ux x uy`
// by `clamp(2 * atan2(sx, sy), -70 deg, +70 deg)` — mirroring the diagonal Left<->Right into
// a symmetric X while leaving the Back-depth component of ALL 3 basis rows unchanged (preventing
// side-view V-flare and forward head-clipping across Great Axes, Great Swords, and other 2H models) —
// then mirrors translation Left<->Right across row0 and offsets outward along Back.
// With a pivot, rotate both orientation and translation by its specified angle instead.
bool compute_crossed_back_weapon_matrix(const float* main_mat, const float* basis_mat,
                                        const float* origin_t, float back_depth_sep,
                                        float* out_mat, const BackCrossPivot* pivot = nullptr) noexcept;

// Computes the constant local-space rigid delta `out_delta = target_mat * inv(ref_mat)` (4x4
// row-major D3D matrices) so `apply_local_rigid_delta(out_delta, ref_mat_frame, out_mat)` keeps
// the holstered sub weapon rigidly bolted to the main weapon during walk/run sway and twist.
bool compute_local_rigid_delta(const float* target_mat, const float* ref_mat,
                               float* out_delta) noexcept;

// Applies a cached local-space rigid delta: `out_mat = delta_mat * ref_mat` (4x4 row-major).
bool apply_local_rigid_delta(const float* delta_mat, const float* ref_mat,
                             float* out_mat) noexcept;

class EngineState {
public:
    EngineState() = default;

    void reset_all();
    void reset_session(std::uint32_t local_character_id = 0);

    void set_enabled(bool on) noexcept { enabled_.store(on, std::memory_order_release); }
    bool enabled() const noexcept { return enabled_.load(std::memory_order_acquire); }

    // Registry & config loading from authoritative JSON payloads.
    bool load_identities_json(std::string_view json_text, std::string_view source_label);
    bool load_weapon_config_json(std::string_view json_text);
    bool load_companions_json(std::string_view json_text);
    bool load_dynamic_spellbooks_json(std::string_view json_text);

    // SOUL-SPELL-001 / SOUL-ACTION-002: Universal Dynamic Spellbook live sync & queries.
    bool observe_ssdsb_frame(std::string_view payload);
    bool dynamic_spellbook_active() const;
    bool is_dynamic_non_blu_spell_allowed(std::uint16_t spell_id) const;
    int resolve_dynamic_spell_name(std::string_view name, int magic_type) const;
    int resolve_classic_spell_name(std::string_view name) const;
    std::uint32_t dynamic_spell_count() const {
        std::lock_guard lock(mutex_);
        return static_cast<std::uint32_t>(dynamic_spells_.size());
    }
    std::string dynamic_spellbook_hash() const {
        std::lock_guard lock(mutex_);
        return dynamic_spellbook_hash_;
    }
    DynamicSpellbookRuntime dynamic_runtime_snapshot() const {
        std::lock_guard lock(mutex_);
        return dynamic_runtime_;
    }
    std::vector<DynamicSpellEntry> all_dynamic_spells() const;
    std::uint32_t dynamic_spellbook_generation() const noexcept {
        return dynamic_spellbook_gen_.load(std::memory_order_acquire);
    }

    // QA-SOUL-COMPANIONS-001: Fail-closed tester-exclusive Soul Echoes Magic visibility & active Echo identity.
    bool observe_sscmp_frame(std::string_view payload);
    void set_companions_enabled(bool on) noexcept;
    bool companions_enabled() const noexcept { return companions_enabled_.load(std::memory_order_acquire); }
    std::uint32_t companion_spell_count() const;
    std::string companion_category_label() const;
    std::string companion_system_name() const;
    bool has_active_echoes() const noexcept { return has_active_echoes_.load(std::memory_order_acquire); }
    std::uint32_t active_echo_count() const;
    bool lookup_active_echo_by_id(std::uint32_t entity_id, ActiveEchoIdentity& out) const;
    void reconcile_party_roster(const std::uint32_t* member_ids, std::size_t count);
    bool resolve_soul_icon_asset(std::string_view soul_key, std::string& out_asset) const;
    bool resolve_party_member_icon_asset(std::uint32_t entity_id, std::string& out_asset) const;

    // Identity queries & updates.
    bool resolve_label(std::uint8_t job, std::uint8_t branch, bool full, std::string& out) const;
    bool soul_key_to_pair(std::string_view key, std::uint8_t& job, std::uint8_t& branch) const;
    bool pair_to_soul_key(std::uint8_t job, std::uint8_t branch, std::string& out_key) const;

    void set_active_soul(std::uint32_t char_id, std::uint8_t job, std::uint8_t branch,
                         std::uint8_t effective_level, bool known, std::string_view source,
                         std::uint64_t now_ms);
    void update_live_job_level(std::uint8_t job, std::uint8_t effective_level);
    void clear_active_soul(std::string_view reason);
    ActiveSoul active_soul() const;
    void begin_player_search();
    void record_search_soul(std::uint32_t id, std::uint8_t job, std::uint8_t branch);
    std::uint8_t player_menu_branch(std::uint32_t id, int job, bool search, std::uint64_t now_ms) const;

    // Action catalog & visibility.
    std::uint32_t replace_actions(std::vector<ActionRecord> records);
    bool upsert_action(ActionRecord record);
    void clear_actions();
    bool set_action_row_limit(std::uint32_t limit);
    std::uint32_t action_row_limit() const noexcept { return action_row_limit_.load(std::memory_order_relaxed); }

    bool lookup_action(ActionKind kind, std::uint16_t action_id, ActionRecord& out) const;
    std::vector<ActionRecord> search_actions(std::string_view query, std::uint32_t max_results = 64) const;

    std::uint32_t replace_visibility(const std::vector<VisibilityRecord>& records);
    void clear_visibility();
    static constexpr std::uint64_t FreeCastReady = std::uint64_t{1} << 63;
    void observe_ward_status(std::string_view fields);
    std::uint64_t spell_menu_key() const;
    std::vector<VisibilityRecord> spell_menu_unlocks(unsigned& level) const;
    VisibilityDecision decide_visibility(ActionKind kind, std::uint16_t action_id, std::uint8_t level_override = 0) const;

    // Weapon eligibility & Phase D presentation queries.
    bool has_weapon_rules_for_active() const;
    bool allows_equipment_slot(std::uint32_t slot, std::uint16_t item) const;
    std::uint32_t restricted_equipment_job(std::uint16_t slots, std::uint16_t item) const;
    void clear_equipment() {
        std::lock_guard lock(mutex_);
        equipment_tracker_.clear_equipment();
    }
    void observe_inventory_count(std::uint8_t bag, std::uint8_t slot, std::uint32_t quantity, std::uint8_t status);
    void observe_inventory_item(std::uint8_t bag, std::uint8_t slot, std::uint16_t item_id,
                                std::uint32_t quantity, std::uint8_t status);
    void observe_equip_slot(std::uint8_t equip_slot, std::uint8_t bag, std::uint8_t inv_slot);
    EquippedSlotSnapshot equipped_slot(std::uint8_t equip_slot) const;
    RangedEquipmentSnapshot ranged_equipment() const;
    bool show_scroll_row(std::uint32_t bag, std::uint8_t slot, std::uint16_t item) const
    {
        if (bag != 0 || !ranged_slots::is_spellfletcher_scroll(item))
            return false;
        std::lock_guard lock(mutex_);
        return enabled() && active_.known &&
               ranged_slots::is_spellfletcher(active_.job, active_.branch, active_.effective_level) &&
               equipment_tracker_.available_scroll(slot, item);
    }
    bool allows_sub_weapon(std::uint16_t main_skill, std::uint16_t main_item_id,
                           std::uint16_t sub_skill, std::uint16_t sub_item_id) const;
    bool allows_dual_2h_menu_item(std::uint16_t sub_skill, std::uint16_t sub_item_id) const;
    bool allows_2h_main_with_sub(std::uint16_t main_skill, std::uint16_t main_item_id,
                                 std::uint16_t sub_skill, std::uint16_t sub_item_id) const;
    void record_local_equipped_weapons(std::uint16_t main_item_id, std::uint16_t main_skill,
                                       std::uint16_t sub_item_id, std::uint16_t sub_skill);
    void upsert_peer_soul(std::uint32_t actor_id, std::uint8_t job, std::uint8_t branch,
                          std::uint8_t effective_level, std::uint64_t now_ms);
    bool authorizes_sub_main_namespace(std::uint32_t actor_id, std::uint16_t sub_model_id,
                                       std::uint64_t now_ms) const;
    void note_bow_action(std::uint32_t actor, std::uint64_t back_ms, std::uint64_t hand_ms);
    bool should_carry_bow(std::uint32_t actor, std::uint64_t now_ms, bool engaged = false) const;
    bool should_hide_weapon_slot(std::uint32_t actor_id, std::uint32_t equip_model_slot,
                                 std::uint64_t now_ms) const;
    bool is_ranged_only_active() const;

    // Packet-driven HUD / Mob / Soulforge / Mastery state updates.
    bool observe_ssma_packet(const std::uint8_t* data, std::size_t length, std::uint64_t now_ms);
    mastery::Snapshot mastery_snapshot() const;
    mastery::Validation validate_mastery(std::uint64_t now_ms) const;
    bool has_active_mastery_soul() const;
    std::string format_mastery_item_preview(const item_pages::Page& page, const item_pages::Selection& selection,
                                            std::uint64_t now_ms) const;
    std::string format_mastery_trait_help(std::uint64_t now_ms, std::string_view base_desc, std::size_t max_chars) const;
    std::string format_mastery_spell_help(std::uint16_t spell_id, std::uint64_t now_ms,
                                          std::string_view base_desc, std::size_t max_chars) const;

    bool observe_oxhud_frame(std::string_view payload, std::uint64_t now_ms);
    bool observe_oxbst_frame(std::string_view payload, std::uint64_t now_ms);
    bool observe_oxmob_frame(std::string_view payload, std::uint64_t now_ms);
    void note_packet_1ff();
    void note_packet_1fc();
    void note_packet_1fd();
    void note_packet_1fe();
    void note_oxtal_frame();
    void note_suppressed_chat_frame();

    HudSnapshot hud_snapshot() const;
    bool mob_status(std::uint32_t server_id, MobStatusSnapshot& out) const;
    std::vector<MobStatusSnapshot> all_mob_statuses() const;
    std::uint32_t tracked_mob_count() const;

    // Hook diagnostics & capability tracking.
    void set_hook_statuses(std::vector<HookStatus> hooks, std::uint32_t capabilities);
    void increment_hook_hit(std::string_view id);
    std::uint32_t capabilities() const noexcept { return capabilities_.load(std::memory_order_acquire); }
    void request_open_core() noexcept { pending_core_opens_.fetch_add(1, std::memory_order_acq_rel); }
    std::uint32_t consume_open_core() noexcept { return pending_core_opens_.exchange(0, std::memory_order_acq_rel); }

    DiagnosticsSnapshot diagnostics() const;

private:
    bool allows_equipment_slot_locked(std::uint32_t slot, std::uint16_t item) const;
    mastery::Validation validate_mastery_locked(std::uint64_t now_ms) const;
    static std::uint64_t make_action_key(std::uint8_t job, std::uint8_t branch, ActionKind kind, std::uint16_t id) noexcept;

    std::atomic<bool> enabled_{false};
    std::atomic<bool> companions_enabled_{false};
    std::atomic<bool> has_active_echoes_{false};
    std::atomic<std::uint32_t> dynamic_spellbook_gen_{0};
    std::atomic<std::uint32_t> capabilities_{0};
    std::atomic<std::uint32_t> action_row_limit_{16};
    std::atomic<std::uint32_t> pending_core_opens_{0};

    mutable std::mutex mutex_;
    std::array<std::array<SoulIdentityEntry, 4>, 23> identities_{}; // [job 1..22][branch 1..3]
    std::unordered_map<std::string, std::uint16_t> key_to_job_branch_; // (job << 8) | branch
    std::uint32_t registry_soul_count_ = 0;
    std::string registry_hash_;
    std::string registry_source_ = "unloaded";

    bool matches_book_locked(std::string_view key) const;
    void reconcile_book_locked();
    bool matins_ready_ = false;
    bool surge_ready_ = false;
    ActiveSoul active_{};
    bool confirmed_empty_soul_ = false;

    std::unordered_map<std::uint64_t, ActionRecord> actions_;
    std::uint32_t action_generation_ = 0;

    std::unordered_map<std::uint64_t, VisibilityRecord> visibility_;
    std::unordered_map<std::uint16_t, CompanionSpellEntry> companion_spells_;
    std::unordered_map<std::string, std::string> soul_key_to_icon_asset_;
    std::array<std::array<std::string, 4>, 23> job_branch_to_icon_asset_{};
    std::unordered_map<std::uint32_t, ActiveEchoIdentity> active_echoes_by_id_;
    std::string companion_hash_;
    std::string companion_category_label_ = "Echoes";
    std::string companion_system_name_ = "Soul Echoes";

    std::unordered_map<std::uint16_t, DynamicSpellEntry> dynamic_spells_;
    std::string dynamic_spellbook_hash_;
    DynamicSpellbookRuntime dynamic_runtime_{};

    std::vector<WeaponRuleRecord> weapon_rules_;
    struct SlotRule {
        int job, branch, level, slot, selector, value;
    };
    std::vector<SlotRule> slot_rules_;
    std::vector<AppearanceMaskRecord> appearance_masks_;
    std::vector<RangedOnlyRecord> ranged_only_;
    std::unordered_map<std::uint32_t, PeerSoulRecord> peers_;
    struct BowRecovery { std::uint64_t back, hand; };
    std::unordered_map<std::uint32_t, BowRecovery> bow_action_until_;
    struct SearchSoul { std::uint8_t job, branch; };
    std::unordered_map<std::uint32_t, SearchSoul> search_souls_;
    std::string weapon_config_hash_;
    std::uint16_t local_equip_main_item_id_ = 0;
    std::uint16_t local_equip_main_skill_ = 0;
    std::uint16_t local_equip_sub_item_id_ = 0;
    std::uint16_t local_equip_sub_skill_ = 0;
    EquipmentTracker equipment_tracker_{};

    HudSnapshot hud_{};
    mastery::Snapshot mastery_{};
    std::unordered_map<std::uint32_t, MobStatusSnapshot> mobs_;

    std::uint32_t packets_1ff_ = 0;
    std::uint32_t packets_1fc_ = 0;
    std::uint32_t packets_1fd_ = 0;
    std::uint32_t packets_1fe_ = 0;
    std::uint32_t packets_oxhud_ = 0;
    std::uint32_t packets_oxmob_ = 0;
    std::uint32_t packets_oxtal_ = 0;
    std::uint32_t suppressed_chat_frames_ = 0;

    std::vector<HookStatus> hooks_;
};

inline void EngineState::observe_ward_status(std::string_view fields)
{
    std::lock_guard lock(mutex_);
    matins_ready_ = surge_ready_ = false;
    while (!fields.empty()) {
        const auto end = fields.find(';');
        const auto field = fields.substr(0, end);
        if (active_.job == 16 && active_.branch == 3 && field.starts_with("surge_rem=")) {
            // SSHD reports whole seconds remaining on Azure Surge.
            const auto value = field.substr(10);
            surge_ready_ = value.find_first_not_of("0123456789") == std::string_view::npos &&
                           value.find_first_not_of('0') != std::string_view::npos;
            break;
        }
        if (active_.job == 3 && active_.branch == 1 && field == "matins=1") {
            matins_ready_ = true;
            break;
        }
        if (end == std::string_view::npos) break;
        fields.remove_prefix(end + 1);
    }
}

// Rebuild on Soul, effective level, ward readiness or catalog changes.
inline std::uint64_t EngineState::spell_menu_key() const
{
    std::lock_guard lock(mutex_);
    const auto generation = dynamic_spellbook_generation();
    if (!enabled() || !active_.known)
        return generation;
    // A replace-base frame can arrive without a new identity or catalog.
    // The optional elemental book also changes its free opener in-place.
    const auto book_key = [](const auto& runtime) -> std::uint64_t {
        if constexpr (requires { runtime.goetist.element; })
            return runtime.goetist.element;
        return 0;
    };
    const bool ready = (matins_ready_ && active_.job == 3 && active_.branch == 1 && active_.effective_level >= 50) ||
                       (surge_ready_ && active_.job == 16 && active_.branch == 3 && active_.effective_level >= 10);
    return (ready ? FreeCastReady : 0) | generation | (std::uint64_t{dynamic_runtime_.active} << 56) |
           (std::uint64_t{dynamic_runtime_.replace_base} << 57) | (book_key(dynamic_runtime_) << 58) |
           (std::uint64_t{active_.job} << 32) |
           (std::uint64_t{active_.branch} << 40) | (std::uint64_t{active_.effective_level} << 48);
}

inline std::vector<VisibilityRecord> EngineState::spell_menu_unlocks(unsigned& level) const
{
    std::lock_guard lock(mutex_);
    std::vector<VisibilityRecord> rules;
    level = active_.effective_level;
    // BLM books and Echoes have their own server-driven resource policies.
    if (!enabled() || !active_.known || level < 10 || active_.job == 4 ||
        (dynamic_runtime_.active && dynamic_runtime_.replace_base))
        return rules;
    for (const auto& [key, rule] : visibility_) {
        if (rule.job == active_.job && rule.branch == active_.branch &&
            rule.kind == ActionKind::Spell && rule.action == VisibilityRuleAction::Show &&
            rule.action_id > 0 && rule.action_id < kTrustSpellBaseId &&
            rule.min_effective_level >= 10 && rule.min_effective_level <= level &&
            !dynamic_spells_.count(rule.action_id))
            rules.push_back(rule);
    }
    return rules;
}

inline void EngineState::observe_inventory_count(std::uint8_t bag, std::uint8_t slot,
                                                 std::uint32_t quantity, std::uint8_t status)
{
    std::lock_guard lock(mutex_);
    equipment_tracker_.on_item_count(bag, slot, quantity, status);
}

inline void EngineState::observe_inventory_item(std::uint8_t bag, std::uint8_t slot, std::uint16_t item_id,
                                                std::uint32_t quantity, std::uint8_t status)
{
    std::lock_guard lock(mutex_);
    equipment_tracker_.on_item_assign(bag, slot, item_id, quantity, status);
}

inline void EngineState::observe_equip_slot(std::uint8_t equip_slot, std::uint8_t bag, std::uint8_t inv_slot)
{
    std::lock_guard lock(mutex_);
    equipment_tracker_.on_equip_slot(equip_slot, bag, inv_slot);
}

inline EquippedSlotSnapshot EngineState::equipped_slot(std::uint8_t equip_slot) const
{
    std::lock_guard lock(mutex_);
    return equipment_tracker_.slot_snapshot(equip_slot);
}

inline void EngineState::note_bow_action(std::uint32_t actor, std::uint64_t back_ms, std::uint64_t hand_ms)
{
    std::lock_guard lock(mutex_);
    if (!actor || (actor != active_.character_id && !peers_.count(actor)))
        return;
    bow_action_until_[actor] = {back_ms, hand_ms};
}

inline bool EngineState::should_carry_bow(std::uint32_t actor, std::uint64_t now_ms, bool engaged) const
{
    if (!enabled() || !actor)
        return false;
    std::lock_guard lock(mutex_);
    const auto action = bow_action_until_.find(actor);
    if (action != bow_action_until_.end() && now_ms < (engaged ? action->second.hand : action->second.back))
        return false;
    if (actor == active_.character_id) {
        return active_.known && ranged_slots::is_spellfletcher(active_.job, active_.branch, active_.effective_level) &&
               ranged_slots::is_rng_bow(equipment_tracker_.slot_snapshot(0).item_id);
    }
    // The combat animation bank only drives the local archer.
    if (engaged)
        return false;
    const auto peer = peers_.find(actor);
    if (peer == peers_.end() || now_ms - peer->second.updated_ms > 120000u)
        return false;
    const auto& p = peer->second;
    // Variable-length peer announcements only carry an active branch, no level.
    return p.job == ranged_slots::kJobRng && p.branch == ranged_slots::kBranchSpellfletcher &&
           (!p.effective_level || p.effective_level >= ranged_slots::kMinSoulLevel);
}

inline bool EngineState::is_ranged_only_active() const
{
    if (!enabled())
        return false;
    std::lock_guard lock(mutex_);
    if (!active_.known || active_.job < 1 || active_.branch < 1)
        return false;
    for (const auto& r : ranged_only_) {
        if (r.job == active_.job && r.branch == active_.branch && r.firearm_only)
            return true;
    }
    return false;
}

inline RangedEquipmentSnapshot EngineState::ranged_equipment() const
{
    std::lock_guard lock(mutex_);
    return equipment_tracker_.ranged_snapshot(enabled(), active_.known, active_.job, active_.branch, active_.effective_level);
}

// Process-global VanaCore-native Soulspire state instance.
EngineState& engine();

} // namespace vanacore::soulspire
