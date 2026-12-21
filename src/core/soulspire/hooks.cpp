#include "flintlock_slots.hpp"
#include "flintlock_models.hpp"
#include "hooks.hpp"
#include "ranged_slots.hpp"
#include "scroll_menu.hpp"
#include "bow_carry.hpp"
#include "spell_menu.hpp"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <type_traits>
#include <vector>

#include "../imports.hpp"
#include "../dats.hpp"
#include "../log.hpp"
#include "../scan.hpp"
#include "commands_menu.hpp"
#include "state.hpp"
#include "retail.hpp"

namespace vanacore::soulspire::hooks {
namespace {

constexpr std::size_t kHelpWindDescMaxChars = 120;

// Verified FFXiMain.dll call-site & prologue patterns (wildcards for ASLR-relocated immediates).
// Derived from audited SoulspireXI FFXiMain.dll layout; each hook resolves its original callee
// dynamically from the 0xE8 displacement at runtime and fails closed individually if absent.
constexpr char kPatMagicRowName[]     = "E8 ?? ?? ?? ?? 8B 5C 24 24 8B 74 24 28 50 56 8D 53 12 52 E8";
constexpr char kPatMagicDesc[]        = "E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 6A 02 50 E8 ?? ?? ?? ?? 8B 86 C0 00 00";
constexpr char kPatMagicTarget[]      = "E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 5F B0 01 5E C3 90 90";
constexpr char kPatMagicIcon[]        = "E8 ?? ?? ?? ?? 83 C4 1C 85 C0 5D 74 12 6A 00 6A 00 68 80 80 80 80 56 53";
constexpr char kPatAbilityDesc[]      = "E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 6A 02 50 E8 ?? ?? ?? ?? 8B 0D ?? ?? ??";
constexpr char kPatAbilityTarget[]    = "E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 5F 5E B0 01 5B C3 90";
constexpr char kPatAbilityIcon[]      = "E8 ?? ?? ?? ?? 83 C4 1C 85 C0 74 12 6A 00 6A 00 68 80 80 80 80 56 53 8B";
constexpr char kPatMagicFilterCall[]  = "E8 ?? ?? ?? ?? 83 C4 04 84 C0 0F 84 C0 00 00 00 81 FE 00 02 00 00 7C 64";
constexpr char kPatAbilityFilterCall[] = "E8 ?? ?? ?? ?? 8B 44 24 1C C7 47 58 01 00 00 00 83 F8 FF 74 08 50 8B CF";
constexpr char kPatCanUseSpell[]      = "A1 ?? ?? ?? ?? 56 8B C8 BA 01 00 00 00 81 E1 FF 00 00 00 57 8B 7C 24 0C";
constexpr char kPatSpellNameLookup[]  = "51 8B 4C 24 08 53 55 83 C8 FF 56 57 85 C9 0F 84 ?? ?? ?? ?? 80 39 00 0F 84 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 85 C9";
constexpr std::ptrdiff_t kSpellLookupTableOperand = 0x1F;
constexpr char kPatMenuSpellReject[]  = "E8 ?? ?? ?? ?? 83 C4 28 84 C0 75 09 5F 5E B8 02 00 00 00 5B C3";
constexpr char kPatMenuSpellRange[]   = "81 FF 00 02 00 00 7C 5C 81 FF E0 02 00 00 7D 5C 66 83 3D ?? ?? ?? ?? 00 7E 09 5F 5E B8 06 00 00 00 5B C3";
constexpr char kPatMenuSpellSuccess[] = "81 FF 00 03 00 00 7D 11 68 E5 01 00 00 E8 ?? ?? ?? ?? 83 C4 04 3C 01 75 06 5F 5E 33 C0 5B C3";
constexpr char kPatItemJobLabel[]     = "E8 ?? ?? ?? ?? 50 8D 4C 24 1C 68 ?? ?? ?? ?? 51 E8 ?? ?? ?? ?? 83 C4 14";
// Native Commands menu ("menu    menuwind") hooks #28-#31 (Status -> Soulspire -> Equipment).
constexpr char kPatMenuWindRestoreCached[] = "E8 ?? ?? ?? ?? 83 7E 10 0E 74 24 8A 46 6E 84 C0 75 1D 8B 4E 0C 85 C9 0F";
constexpr char kPatMenuWindRestoreFresh[]  = "E8 ?? ?? ?? ?? 8B 4E 0C 85 C9 74 05 8B 11 FF 52 04 8A 44 24 38 84 C0 74";
constexpr char kPatMenuWindNextButton[]    = "E8 ?? ?? ?? ?? 8B F8 66 85 FF 0F 8C 84 01 00 00 57 8B CE E8";
constexpr char kPatMenuWindKeyItem[]       = "0F BF 44 24 04 83 C0 FD 56 83 F8 19 8B F1 0F 87 CF 02 00 00 33 C9 8A 88";
// Phase D weapon equipment & 3D presentation hooks (#22, #25-#27, #32-#35).
constexpr char kPatCanEquipInSlot[]        = "E8 ?? ?? ?? ?? 84 C0 75 24 FE 8E B3 01 00 00 5F 5E 5D 32 C0 5B 83 C4 10";
constexpr char kPatSubWeaponEquip[]        = "68 8B 00 00 00 E8 ?? ?? ?? ?? E9 D7 00 00 00 8A 44 24 10 84 C0 0F 84 DD";
// Same KmItem::Sort prologue as itemlist.cpp. Patch only the Equipment caller.
constexpr char kPatItemSort[] = "A1 ?? ?? ?? ?? 83 EC 08 85 C0 53 55 56 57 8B D1 0F 84 ?? ?? ?? ?? 8B 44 24 1C 8B 5C 24 20 89 42 10 "
                                "8A 44 24 28 84 C0 89 5A 0C";
constexpr char kPatSubMenuFilter[]         = "85 46 F4 74 5F 8B 42 0C 33 DB 8A 5C 10 18 8D 04 C0 8D 04 C0 03 D8 66 89";
constexpr char kPatSub2HMainEquip[]        = "68 99 00 00 00 E8 ?? ?? ?? ?? 8A 8E B3 01 00 00 FE C9 88 8E B3 01 00 00";
constexpr char kPatGetInventoryItem[]      = "8B 15 ?? ?? ?? ?? 85 D2 75 03 33 C0 C3 8B 44 24 04 8B 4C 24 08 56 8B F1";
constexpr char kPatGetItemResource[]       = "B8 AC 15 00 00 E8 ?? ?? ?? ?? 56 8B B4 24 B4 15 00 00 57 8B F9 85 F6 0F";
constexpr char kPatPcSubModelResolve[]     = "8D 4C 6D 00 C1 E1 04 8B 04 95 ?? ?? ?? ?? 89 44 24 24 8D 34 01 8B 04 01";
constexpr char kPatAttachEquipModel[]      = "8A 44 24 10 53 8B 5C 24 0C 55 C1 FB 0C 83 E3 0F 56 84 C0 57 8B F1 0F 84";
constexpr char kPatModelPartAddMesh[]      = "E8 ?? ?? ?? ?? 8B 0E E8 ?? ?? ?? ?? 6A 00 8D 4C 24 14 E8 ?? ?? ?? ?? 8B";
constexpr char kPatModelPartMarkSubBone[]  = "6A 7F 8B CB E8 ?? ?? ?? ?? 85 C0 74 04 C6 04 38 80 6A 7E 8B CB E8";
constexpr char kPatMeshVfn28[]             = "8B 41 08 85 C0 74 49 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 85 C0 74 39 33 C9 66 39 48 40";
constexpr char kPatModelMeshDraw[]         = "8B 54 24 24 55 52 8B 54 24 34 53 52 FF 50 1C 8B 3F 83 C7 04 8B 37 85 F6";

// Disambiguators for magic vs ability row name/desc/icon (both share similar surrounding code):
// MagicRowName has `0x5D` (pop ebp) right after icon call; AbilityRowName does not.
// We verify exact unique target callees after scan so magic and ability hooks never cross-bind.

struct CallPatch {
    std::uint8_t* site = nullptr;
    std::uint8_t original[5]{};
    std::uint8_t installed[5]{};
    std::uintptr_t original_callee = 0;

    bool install(std::uintptr_t address, void* replacement) noexcept
    {
        if (address == 0 || replacement == nullptr)
            return false;
        auto* p = reinterpret_cast<std::uint8_t*>(address);
        if (p[0] != 0xE8u)
            return false;
        std::int32_t orig_rel = 0;
        std::memcpy(&orig_rel, p + 1, 4);
        original_callee = address + 5 + static_cast<std::uintptr_t>(static_cast<std::intptr_t>(orig_rel));
        std::memcpy(original, p, 5);
        installed[0] = 0xE8u;
        const std::int32_t new_rel = static_cast<std::int32_t>(
            reinterpret_cast<std::uintptr_t>(replacement) - (address + 5));
        std::memcpy(installed + 1, &new_rel, 4);

        DWORD protect = 0, ignored = 0;
        if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &protect))
            return false;
        std::int32_t expected_rel = 0;
        std::memcpy(&expected_rel, original + 1, 4);
        const LONG prev = InterlockedCompareExchange(
            reinterpret_cast<volatile LONG*>(p + 1),
            static_cast<LONG>(new_rel),
            static_cast<LONG>(expected_rel));
        FlushInstructionCache(GetCurrentProcess(), p, 5);
        VirtualProtect(p, 5, protect, &ignored);
        if (prev != static_cast<LONG>(expected_rel))
            return false;
        site = p;
        return true;
    }

    void uninstall() noexcept
    {
        if (site == nullptr)
            return;
        if (std::memcmp(site, installed, 5) == 0) {
            DWORD protect = 0, ignored = 0;
            if (VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &protect)) {
                std::int32_t cur_rel = 0, orig_rel = 0;
                std::memcpy(&cur_rel, installed + 1, 4);
                std::memcpy(&orig_rel, original + 1, 4);
                InterlockedCompareExchange(
                    reinterpret_cast<volatile LONG*>(site + 1),
                    static_cast<LONG>(orig_rel),
                    static_cast<LONG>(cur_rel));
                FlushInstructionCache(GetCurrentProcess(), site, 5);
                VirtualProtect(site, 5, protect, &ignored);
            }
        }
        site = nullptr;
    }
};

// imports::jump / imports::detour overwrites the first 5 bytes of a site; restore them on teardown.
struct JumpPatch {
    std::uint8_t* site = nullptr;
    std::uint8_t original[5]{};
    std::uint8_t installed[5]{};

    bool install(std::uintptr_t address, void* replacement, std::size_t prologue = 0,
                 void** trampoline = nullptr) noexcept
    {
        if (address == 0 || replacement == nullptr)
            return false;
        auto* code = reinterpret_cast<std::uint8_t*>(address);
        std::memcpy(original, code, sizeof(original));
        if (trampoline != nullptr) {
            *trampoline = imports::detour(code, prologue, replacement);
            if (*trampoline == nullptr)
                return false;
        } else if (!imports::jump(code, replacement)) {
            return false;
        }
        std::memcpy(installed, code, sizeof(installed));
        site = code;
        return true;
    }

    void uninstall() noexcept
    {
        if (site == nullptr || std::memcmp(site, installed, sizeof(installed)) != 0)
            return;
        DWORD protect = 0;
        if (!VirtualProtect(site, sizeof(original), PAGE_EXECUTE_READWRITE, &protect))
            return;
        std::memcpy(site, original, sizeof(original));
        FlushInstructionCache(GetCurrentProcess(), site, sizeof(original));
        DWORD ignored = 0;
        VirtualProtect(site, sizeof(original), protect, &ignored);
        site = nullptr;
    }
};

using ActionIconFn      = void*(__cdecl*)(std::uint32_t, std::uint32_t);
using SpellNameLookupFn = int(__cdecl*)(const char*, int, int);
using CanShowSpellFn    = std::uint8_t(__cdecl*)(const std::uint8_t*);
using JobLookupFn    = const char*(__cdecl*)(int, int);
using FfxiOpNewFn            = void*(__cdecl*)(std::uint32_t);
using FfxiOpDeleteFn         = void(__cdecl*)(void*);
using FfxiPlayConfirmSoundFn = void(__cdecl*)(void);
using FfxiFrameUpdateBoxFn   = void(__fastcall*)(void*, void*, std::uint8_t);
using FfxiBtnCtorFn          = void*(__fastcall*)(void*, void*, void*);
using FfxiBtnInitFn          = void(__fastcall*)(void*, void*, const void*);
using FfxiBtnRecalcRectFn    = void(__fastcall*)(void*, void*, std::int32_t, std::int32_t, std::uint8_t);
using FfxiBtnUpdateSpriteFn  = void(__fastcall*)(void*, void*, std::uint8_t);
using FfxiBtnSetStateFn      = void(__fastcall*)(void*, void*, std::uint32_t);
using FfxiListPushBackFn     = void(__fastcall*)(void*, void*, void*);
using FfxiCloseMenuFn        = void(__fastcall*)(void*, void*, void*, std::int32_t);
using GetInventoryItemFn     = const std::uint8_t*(__cdecl*)(std::uint32_t, std::uint32_t);
using GetItemResourceFn      = const std::uint8_t*(__fastcall*)(void*, void*, std::uint32_t);
using CanEquipItemInSlotFn   = std::uint8_t(__fastcall*)(void*, void*, const std::uint8_t*, std::uint32_t);
using AttachEquipModelFn     = void(__fastcall*)(void*, void*, void*, std::uint32_t, std::uint32_t, std::uint8_t);
using ModelPartAddMeshFn     = void*(__fastcall*)(void*, void*, void*);
using LookupBoneIndexFn      = std::uint32_t(__fastcall*)(void*, void*, std::int32_t);
using ResolveResourceFn      = void*(__fastcall*)(void*, void*, void*);

// Saved originals & call patches
CallPatch g_magic_row_patch{};
CallPatch g_magic_desc_patch{};
CallPatch g_magic_target_patch{};
CallPatch g_magic_icon_patch{};
CallPatch g_ability_row_patch{};
CallPatch g_ability_desc_patch{};
CallPatch g_ability_target_patch{};
CallPatch g_ability_icon_patch{};
JumpPatch g_magic_list_blu_bypass_patch{};
CallPatch g_ability_filter_call_patch{};
JumpPatch g_menu_spell_elig_patch{};
CallPatch g_item_job_patch{};
CallPatch g_compare_equipment_patch{};
CallPatch g_equipment_sort_patch{};
CallPatch g_confirm_equipment_patch{};
using ItemSortFn = void(__fastcall*)(std::uint8_t*, void*, int, int, int, int);
ItemSortFn g_orig_equipment_sort = nullptr;
unsigned g_item_table_offset = 0;
CallPatch g_tooltip_jobs_patch{};
CallPatch g_full_job1_patch{};
CallPatch g_full_job2_patch{};
CallPatch g_menuwind_restore_cached_patch{};
CallPatch g_menuwind_restore_fresh_patch{};
CallPatch g_menuwind_next_button_patch{};
CallPatch g_can_equip_in_slot_patch{};
CallPatch g_model_part_add_mesh_patch{};
CallPatch g_model_part_mark_sub_bone_patch{};
JumpPatch g_can_use_spell_patch{};
JumpPatch g_missing_spell_bit_patch{};
JumpPatch g_menuwind_key_item_patch{};
JumpPatch g_sub_weapon_equip_patch{};
JumpPatch g_sub_menu_filter_patch{};
JumpPatch g_sub_2h_main_equip_patch{};
JumpPatch g_pc_sub_model_resolve_patch{};
JumpPatch g_attach_equip_model_patch{};
JumpPatch g_model_mesh_draw_patch{};

std::uintptr_t g_orig_magic_name = 0;
std::uintptr_t g_orig_magic_desc = 0;
std::uintptr_t g_orig_magic_target = 0;
ActionIconFn   g_orig_magic_icon = nullptr;
std::uintptr_t g_orig_ability_name = 0;
std::uintptr_t g_orig_ability_desc = 0;
std::uintptr_t g_orig_ability_target = 0;
ActionIconFn   g_orig_ability_icon = nullptr;
CanShowSpellFn g_orig_can_use_spell = nullptr;
std::uintptr_t g_orig_set_list_count = 0;
std::uint8_t** g_ability_list_slot = nullptr;
SpellNameLookupFn g_orig_spell_name_lookup = nullptr;
std::uint8_t** g_spell_lookup_table_slot = nullptr;
std::uintptr_t g_menu_spell_range_resume = 0;
std::uintptr_t g_menu_spell_success_resume = 0;
std::uintptr_t g_menu_spell_reject_resume = 0;
std::uintptr_t g_magic_list_blu_check_resume = 0;
std::uintptr_t g_magic_list_add_row_resume = 0;
JobLookupFn    g_orig_item_job = nullptr;
using CompareEquipmentFn = std::uint8_t(__fastcall*)(void*, void*, const std::uint8_t*);
using TooltipJobsFn = void(__fastcall*)(const std::uint8_t*, void*, char*, unsigned, std::uint32_t);
CompareEquipmentFn g_orig_compare_equipment = nullptr;
TooltipJobsFn g_orig_tooltip_jobs = nullptr;
JobLookupFn    g_orig_full_job1 = nullptr;
JobLookupFn    g_orig_full_job2 = nullptr;

// Native Commands menu ("menu    menuwind") state & callees (Hooks #28-#31).
std::uintptr_t         g_orig_restore_saved_cursor = 0;
std::uintptr_t         g_orig_get_next_button = 0;
std::uintptr_t         g_menuwind_key_item_resume = 0;
void*                  g_menu_manager_instance = nullptr;
FfxiOpNewFn            g_orig_ffxi_new = nullptr;
FfxiOpDeleteFn         g_orig_ffxi_delete = nullptr;
FfxiPlayConfirmSoundFn g_orig_play_confirm_sound = nullptr;
FfxiFrameUpdateBoxFn   g_orig_frame_update_box = nullptr;
FfxiBtnCtorFn          g_orig_btn_ctor = nullptr;
FfxiBtnInitFn          g_orig_btn_init = nullptr;
FfxiBtnRecalcRectFn    g_orig_btn_recalc_rect = nullptr;
FfxiBtnUpdateSpriteFn  g_orig_btn_update_sprite = nullptr;
FfxiBtnSetStateFn      g_orig_btn_set_state = nullptr;
FfxiListPushBackFn     g_orig_list_push_back = nullptr;
FfxiCloseMenuFn        g_orig_close_menu = nullptr;

std::mutex g_commands_menu_mutex;
const ::soulspire::native::NativeMenuButtonRes g_soulspire_btn_res = ::soulspire::native::make_soulspire_button_res();
const ::soulspire::native::NativeMenuButtonData g_soulspire_btn_data = {
    &g_soulspire_btn_res,
    nullptr,
    ::soulspire::native::kCommandsSoulspireHelp,
    ::soulspire::native::kCommandsSoulspireTitle,
    0u
};
std::unique_ptr<::soulspire::native::SoulspireMenuSpriteBank> g_commands_sprite_banks[::soulspire::native::kMaxCommandsSpriteBanks]{};
std::size_t g_last_commands_sprite_bank = 0;
std::atomic<const std::uint8_t*> g_active_menuwind_data{nullptr};
std::atomic<std::uint32_t> g_commands_injected{0};
std::atomic<bool> g_commands_ever_injected{false};

// Phase D weapon equipment & 3D presentation state/callees (#22, #25-#27, #32-#35).
void**                 g_item_res_mgr_slot = nullptr;
GetInventoryItemFn     g_orig_get_inv_item = nullptr;
GetItemResourceFn      g_orig_get_item_res = nullptr;
CanEquipItemInSlotFn   g_orig_can_equip_in_slot = nullptr;
std::uintptr_t         g_sub_weapon_allow_resume = 0;
std::uintptr_t         g_sub_weapon_deny_resume = 0;
std::uintptr_t         g_sub_menu_allow_resume = 0;
std::uintptr_t         g_sub_menu_skip_resume = 0;
std::uintptr_t         g_sub_2h_main_allow_resume = 0;
std::uintptr_t         g_sub_2h_main_deny_resume = 0;
std::uintptr_t         g_pc_sub_model_resume = 0;
const flintlock::ModelGroups* const* g_pc_look_tables = nullptr;
const flintlock::PairTables g_flintlock_tables{};
bool g_flintlock_pair_assets = false;
AttachEquipModelFn     g_orig_attach_equip_model = nullptr;
ModelPartAddMeshFn     g_orig_model_part_add_mesh = nullptr;
LookupBoneIndexFn      g_orig_lookup_bone_index = nullptr;
void**                 g_res_mgr_slot = nullptr;
ResolveResourceFn      g_orig_resolve_resource = nullptr;
std::uintptr_t         g_model_mesh_draw_resume = 0;

// Verified FFXI SK2 weapon & character basis bones (consistent across all 7 playable race skeletons / 8 models):
//   0x00 = Root bone b0 (matrices[0], rotAnim=false across all 7 races; row0=+Right, row1=+Down, row2=+Back)
//   0x01 = Upper torso/spine bone (centerline origin o for holstered crossed-back X mirroring)
//   0x72 = 1H Main weapon bone (wep0); 2H weapons can reference another bone in os2_res->boneTable,
//          so we read the exact bone index(es) directly from os2_res->boneTable at draw time.
//   0x7A = Sub weapon bone (wep1: e.g. Hume F bone 96, Hume M 20, Elvaan M 94, Elvaan F 48, Taru 67, Mithra 107, Galka 97)
//   0x7F = Left-hand attachment locator (diagnostic reference)
constexpr std::int32_t kSk2TagSpineBone      = 0x01;
constexpr std::int32_t kSk2TagMainWeaponBone = 0x72;
constexpr std::int32_t kSk2TagSubWeaponBone  = 0x7A;
constexpr std::int32_t kSk2TagLeftHandBone   = 0x7F;
constexpr float        kHolsteredBackDepthSep = 0.038f; // 3.8 cm uniform parallel separation along Back normal

constexpr std::size_t kMaxSavedWeaponBones = 8u;
struct HolsteredCrossCache {
    bool          has_x = false;
    bool          locked = false;
    std::uint8_t  settle_frames = 0;
    std::size_t   bone_count = 0;
    std::uint32_t bones[kMaxSavedWeaponBones]{};
    float         x_cross[kMaxSavedWeaponBones][16]{}; // M_sub = x_cross * M_main
    float         last_rel_b0[3]{};
    float         last_shaft_b0[3]{};
};

struct SubOffhandMeshEntry {
    void*               actor = nullptr;
    void*               model_part = nullptr;
    void*               mesh = nullptr;
    std::uint32_t       bow_owner = 0; // Zero identifies the existing dual-wield attachment.
    HolsteredCrossCache holstered_cache{};
};
constexpr std::size_t kMaxSubOffhandMeshes = 64u;
std::mutex g_sub_offhand_mesh_mutex;
SubOffhandMeshEntry g_sub_offhand_meshes[kMaxSubOffhandMeshes]{};
std::atomic<std::uint32_t> g_sub_offhand_mesh_count{0};
std::atomic<std::uint32_t> g_berserker_sub_swap_log_count{0};
float g_berserker_sub_swap_last_t[3]{};
std::atomic<std::uint32_t> g_berserker_sub_holstered_log_count{0};
float g_berserker_sub_holstered_last_t[3]{};

thread_local std::uint32_t g_tls_bow_owner = 0;
thread_local void* g_tls_weapon_attach_actor = nullptr;

struct SavedBoneMatrixEntry {
    float* target = nullptr;
    float  saved[16]{};
};
struct SavedBoneMatrixState {
    std::size_t          count = 0;
    SavedBoneMatrixEntry entries[kMaxSavedWeaponBones]{};
};
thread_local SavedBoneMatrixState g_tls_saved_main_weapon_bone{};

inline std::uint16_t read_u16_le(const std::uint8_t* p) noexcept
{
    std::uint16_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

inline std::uint32_t read_u32_le(const std::uint8_t* p) noexcept
{
    std::uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

// Thread-local string buffers for FFXiMain.dll UI callbacks (game thread only).
thread_local std::int32_t g_tls_magic_id = -1;
thread_local std::int32_t g_tls_ability_id = -1;
thread_local char g_tls_name[96]{};
thread_local char g_tls_row[96]{};
thread_local char g_tls_desc[208]{};
thread_local char g_tls_job_short[16]{};
thread_local char g_tls_job_full[48]{};

bool g_attempted = false;

ActionKind kind_for_ability(std::int32_t id) noexcept
{
    return (id >= 0 && id < 512) ? ActionKind::WeaponSkill : ActionKind::Ability;
}

const char* __stdcall resolve_magic_row(std::int32_t spell_id) noexcept
{
    g_tls_magic_id = spell_id;
    if (spell_id < 0 || spell_id > 1023)
        return nullptr;
    ActionRecord rec{};
    if (!engine().lookup_action(ActionKind::Spell, static_cast<std::uint16_t>(spell_id), rec) || rec.name.empty())
        return nullptr;
    const std::string compacted = compact_action_row_name(rec.name, engine().action_row_limit());
    std::snprintf(g_tls_row, sizeof(g_tls_row), "%s", compacted.c_str());
    engine().increment_hook_hit("magic_row_name");
    return g_tls_row;
}

const char* __stdcall resolve_magic_target(std::int32_t spell_id) noexcept
{
    if (spell_id < 0 || spell_id > 1023)
        return nullptr;
    ActionRecord rec{};
    if (!engine().lookup_action(ActionKind::Spell, static_cast<std::uint16_t>(spell_id), rec) || rec.name.empty())
        return nullptr;
    std::snprintf(g_tls_name, sizeof(g_tls_name), "%s", rec.name.c_str());
    engine().increment_hook_hit("magic_target");
    return g_tls_name;
}

const char* __stdcall resolve_magic_desc(std::int32_t spell_id) noexcept
{
    if (spell_id < 0 || spell_id > 1023)
        return nullptr;
    ActionRecord rec{};
    if (!engine().lookup_action(ActionKind::Spell, static_cast<std::uint16_t>(spell_id), rec) || rec.description.empty())
        return nullptr;
    const std::string fmt = format_action_description(rec.description, kHelpWindDescMaxChars);
    std::snprintf(g_tls_desc, sizeof(g_tls_desc), "%s", fmt.c_str());
    engine().increment_hook_hit("magic_desc");
    return g_tls_desc;
}

void* __cdecl hook_magic_icon(std::uint32_t v1, std::uint32_t v2) noexcept
{
    const std::int32_t id = g_tls_magic_id;
    g_tls_magic_id = -1;
    if (id >= 0 && id <= 1023) {
        ActionRecord rec{};
        if (engine().lookup_action(ActionKind::Spell, static_cast<std::uint16_t>(id), rec)) {
            bool changed = false;
            if (rec.icon_id != 0xFFFFu) { v1 = rec.icon_id; changed = true; }
            if (rec.icon_id_v2 != 0xFFFFu) { v2 = rec.icon_id_v2; changed = true; }
            if (changed)
                engine().increment_hook_hit("magic_icon");
        }
    }
    return g_orig_magic_icon(v1, v2);
}

const char* __stdcall resolve_ability_row(std::int32_t ability_id) noexcept
{
    g_tls_ability_id = ability_id;
    if (ability_id < 0 || ability_id > 2047)
        return nullptr;
    ActionRecord rec{};
    if (!engine().lookup_action(kind_for_ability(ability_id), static_cast<std::uint16_t>(ability_id), rec) || rec.name.empty())
        return nullptr;
    const std::string compacted = compact_action_row_name(rec.name, engine().action_row_limit());
    std::snprintf(g_tls_row, sizeof(g_tls_row), "%s", compacted.c_str());
    engine().increment_hook_hit("ability_row_name");
    return g_tls_row;
}

const char* __stdcall resolve_ability_target(std::int32_t ability_id) noexcept
{
    if (ability_id < 0 || ability_id > 2047)
        return nullptr;
    ActionRecord rec{};
    if (!engine().lookup_action(kind_for_ability(ability_id), static_cast<std::uint16_t>(ability_id), rec) || rec.name.empty())
        return nullptr;
    std::snprintf(g_tls_name, sizeof(g_tls_name), "%s", rec.name.c_str());
    engine().increment_hook_hit("ability_target");
    return g_tls_name;
}

const char* __stdcall resolve_ability_desc(std::int32_t ability_id) noexcept
{
    if (ability_id < 0 || ability_id > 2047)
        return nullptr;
    ActionRecord rec{};
    if (!engine().lookup_action(kind_for_ability(ability_id), static_cast<std::uint16_t>(ability_id), rec) || rec.description.empty())
        return nullptr;
    const std::string fmt = format_action_description(rec.description, kHelpWindDescMaxChars);
    std::snprintf(g_tls_desc, sizeof(g_tls_desc), "%s", fmt.c_str());
    engine().increment_hook_hit("ability_desc");
    return g_tls_desc;
}

void* __cdecl hook_ability_icon(std::uint32_t v1, std::uint32_t v2) noexcept
{
    const std::int32_t id = g_tls_ability_id;
    g_tls_ability_id = -1;
    if (id >= 0 && id <= 2047) {
        ActionRecord rec{};
        if (engine().lookup_action(kind_for_ability(id), static_cast<std::uint16_t>(id), rec)) {
            bool changed = false;
            if (rec.icon_id != 0xFFFFu) { v1 = rec.icon_id; changed = true; }
            if (rec.icon_id_v2 != 0xFFFFu) { v2 = rec.icon_id_v2; changed = true; }
            if (changed)
                engine().increment_hook_hit("ability_icon");
        }
    }
    return g_orig_ability_icon(v1, v2);
}

std::uint8_t* g_spell_res_table_base = nullptr;
std::uint64_t g_spell_res_applied_gen = 0;
MagicOriginals g_spell_res_originals;

void restore_dynamic_spell_res_table() noexcept
{
    if (g_spell_res_table_base == nullptr || g_spell_res_originals.empty())
        return;
    for (const auto& [sid, orig] : g_spell_res_originals) {
        if (sid >= 1 && sid <= 1023) {
            std::memcpy(g_spell_res_table_base + static_cast<std::size_t>(sid) * 100u, orig.data(), orig.size());
        }
    }
    g_spell_res_originals.clear();
    g_spell_res_applied_gen = 0;
}

void sync_dynamic_spell_res_table(const std::uint8_t* observed_spell_res, std::uint16_t observed_id) noexcept
{
    if (observed_spell_res == nullptr || observed_id == 0 || observed_id > 1023)
        return;
    const auto gen = engine().spell_menu_key();
    // Derive base of FFXiMain's 1024x100-byte spell resource table and sanity-check entry #1 (Cure).
    std::uint8_t* candidate_base = const_cast<std::uint8_t*>(observed_spell_res) - static_cast<std::size_t>(observed_id) * 100u;
    // Require the validated game table. Ignore individual
    // temporary row copies passed through the same predicate.
    if (!g_spell_lookup_table_slot || *g_spell_lookup_table_slot != candidate_base)
        return;
    if (candidate_base == g_spell_res_table_base && g_spell_res_applied_gen == gen)
        return;
    std::uint16_t cure_id = 0;
    std::uint16_t cure_type = 0;
    std::memcpy(&cure_id, candidate_base + 100u, sizeof(cure_id));
    std::memcpy(&cure_type, candidate_base + 102u, sizeof(cure_type));
    if (cure_id != 1u || cure_type != 1u)
        return;

    if (candidate_base == g_spell_res_table_base)
        restore_dynamic_spell_res_table();
    else
        g_spell_res_originals.clear(); // Never write to a replaced allocation.
    // Keep the validated table even before identity arrives so a list
    // already open on zone-in or level-up can refresh on the next frame.
    g_spell_res_table_base = candidate_base;
    const auto identity = engine().active_soul();
    if (!engine().enabled() || !identity.known || identity.effective_level < 10) {
        g_spell_res_applied_gen = gen;
        return;
    }
    const auto spells = engine().all_dynamic_spells();
    for (const auto& sp : spells) {
        if (sp.spell_id == 0 || sp.spell_id > 1023)
            continue;
        std::uint8_t* entry = g_spell_res_table_base + static_cast<std::size_t>(sp.spell_id) * 100u;
        if (g_spell_res_originals.find(sp.spell_id) == g_spell_res_originals.end()) {
            std::array<std::uint8_t, 100> snap{};
            std::memcpy(snap.data(), entry, snap.size());
            g_spell_res_originals.emplace(sp.spell_id, snap);
        }
        std::memcpy(entry + 0, &sp.spell_id, sizeof(sp.spell_id));
        std::memcpy(entry + 2, &sp.client_magic_type, sizeof(sp.client_magic_type));
        std::memcpy(entry + 4, &sp.client_element, sizeof(sp.client_element));
        std::memcpy(entry + 6, &sp.client_valid_targets, sizeof(sp.client_valid_targets));
        std::memcpy(entry + 8, &sp.server_skill, sizeof(sp.server_skill));
        std::memcpy(entry + 10, &sp.mp_cost, sizeof(sp.mp_cost));
        entry[12] = sp.client_cast_qsec;
        entry[13] = sp.client_recast_qsec;
        // Retail FFXI spell_res stores 24 uint16_t job unlock levels at +14..+61 (48 bytes).
        // Set all job levels to 0xFFFF except the owning Soul's jobId at uint16_t(unlock_level).
        std::memset(entry + 14, 0xFF, 48);
        std::memset(entry + 92, 0, 4); // No inherited retail job/level rule.
        if (sp.job_id >= 1 && sp.job_id <= 22) {
            const std::uint16_t ulvl = static_cast<std::uint16_t>(sp.unlock_level);
            std::memcpy(entry + 14u + static_cast<std::size_t>(sp.job_id) * 2u, &ulvl, sizeof(ulvl));
        }
        // Ensure valid Black Magic icon slot (v1=8, v2=240) when repurposing unused BLU spell slots.
        const std::uint16_t dsb_icon_v1 = 8u;
        const std::uint16_t dsb_icon_v2 = 240u;
        std::memcpy(entry + 64u, &dsb_icon_v1, sizeof(dsb_icon_v1));
        std::memcpy(entry + 66u, &dsb_icon_v2, sizeof(dsb_icon_v2));
        // Clear BLU-inherited requirements/range/AoE/cursor fields (SOUL-ACTION-002):
        // Self spells (0x01) use range=0, cursor=0x01; enemy/ally spells use range=12 (20y), cursor=0x0D/0x00.
        entry[68] = 0u;
        entry[69] = (sp.client_valid_targets == 0x01u) ? 0u : 12u;
        entry[70] = 0u;
        entry[71] = 0u;
        entry[72] = (sp.client_valid_targets == 0x01u)
            ? 0x01u
            : ((sp.client_valid_targets & 0x20u) != 0u ? 0x0Du : 0x00u);
    }
    unsigned effective_level = 0;
    const auto rules = engine().spell_menu_unlocks(effective_level);
    apply_soul_spells(candidate_base, g_spell_res_originals, rules, effective_level, (gen & EngineState::MatinsReady) != 0);
    g_spell_res_applied_gen = gen;
}

// SOUL-ACTION-002: Consolidates magic_list_filter (0x22DAB9 -> 0x22DAC9: `cmp esi, 0x200; jl +0x64`).
// Retail Magic::Populate gates all spell IDs >= 512 through Blue Magic set-spell checks even when
// CanShowSpell (0x22CDE0) returns 1 and spell_res->Type is Black Magic. For active non-BLU dynamic
// spells in the retail BLU range (512..735), jump to the add-row path (0x22DB35).
// Otherwise the thunk replays the comparison and resumes at the original branch.
std::uint8_t __stdcall should_bypass_magic_list_blu_check(std::uint32_t spell_id) noexcept
{
    if (engine().enabled() && spell_id >= 0x200u && spell_id < 0x2E0u &&
        engine().is_dynamic_non_blu_spell_allowed(static_cast<std::uint16_t>(spell_id))) {
        engine().increment_hook_hit("magic_list_filter");
        return 1;
    }
    return 0;
}

std::uint8_t __cdecl hook_magic_filter(const std::uint8_t* spell_res)
{
    if (spell_res != nullptr) {
        std::uint16_t spell_id = 0;
        std::memcpy(&spell_id, spell_res, sizeof(spell_id));
        if (spell_id > 0 && spell_id <= 1023) {
            sync_dynamic_spell_res_table(spell_res, spell_id);
            if (!engine().enabled())
                return g_orig_can_use_spell(spell_res);
            const VisibilityDecision d = engine().decide_visibility(ActionKind::Spell, spell_id);
            if (d == VisibilityDecision::Hide) {
                engine().increment_hook_hit("magic_list_filter");
                return 0;
            }
            if (d == VisibilityDecision::Show) {
                engine().increment_hook_hit("magic_list_filter");
                return 1;
            }
        }
    }
    return g_orig_can_use_spell(spell_res);
}

int __cdecl hook_spell_name_lookup(const char* name, int magic_type, int check_eligibility)
{
    auto* table = (g_spell_lookup_table_slot != nullptr) ? *g_spell_lookup_table_slot : nullptr;
    if (name != nullptr && *name != '\0' && table != nullptr) {
        sync_dynamic_spell_res_table(table + 100u, 1);
        if (!engine().enabled())
            return g_orig_spell_name_lookup(name, magic_type, check_eligibility);
        if (const int spell_id = engine().resolve_dynamic_spell_name(name, magic_type); spell_id != 0) {
            if (check_eligibility != 0)
                engine().increment_hook_hit("missing_spell_bit");
            return spell_id;
        }
    }

    const int result = g_orig_spell_name_lookup(name, magic_type, check_eligibility);
    if (!engine().enabled() || result != -2 || table == nullptr)
        return result;

    // The original missing-bit hook let explicitly shown spells through when the
    // learned bit was absent. Retry only that retail failure with the check disabled.
    const int spell_id = g_orig_spell_name_lookup(name, magic_type, 0);
    if (spell_id > 0 && spell_id <= 1023 &&
        engine().decide_visibility(ActionKind::Spell, static_cast<std::uint16_t>(spell_id)) ==
            VisibilityDecision::Show) {
        engine().increment_hook_hit("missing_spell_bit");
        return spell_id;
    }
    return result;
}

std::uint8_t __stdcall decide_menu_spell_range(std::uint32_t spell_id) noexcept
{
    if (!engine().enabled() || spell_id > 1023u)
        return 0;

    const auto id = static_cast<std::uint16_t>(spell_id);
    if (engine().decide_visibility(ActionKind::Spell, id) == VisibilityDecision::Hide) {
        engine().increment_hook_hit("menu_spell_elig");
        return 2;
    }
    if (spell_id >= 0x200u && spell_id < 0x300u && engine().is_dynamic_non_blu_spell_allowed(id)) {
        engine().increment_hook_hit("menu_spell_elig");
        return 1;
    }
    return 0;
}

// Phase B.2 Hook #20 (ability_list_filter @ 0x22562F):
// Compacts Ability / WeaponSkill menu rows in-place before SetListCount,
// preserving the fail-open Unmanaged policy for vanilla actions.
void __stdcall compact_ability_menu_rows(std::uint8_t* menu_obj, std::int32_t* count_ptr, std::int32_t* saved_sel_ptr) noexcept
{
    if (menu_obj == nullptr || count_ptr == nullptr || *count_ptr <= 0)
        return;
    if (g_ability_list_slot == nullptr)
        return;
    const ActiveSoul soul = engine().active_soul();
    if (!soul.known || soul.effective_level == 0)
        return;

    std::uint8_t* list_obj = *g_ability_list_slot;
    if (list_obj == nullptr)
        return;
    auto* rows = *reinterpret_cast<std::uint32_t**>(menu_obj + 0x20);
    const std::int32_t capacity = *reinterpret_cast<const std::int32_t*>(menu_obj + 0x44);
    if (rows == nullptr || capacity <= 0)
        return;

    const std::int32_t total_raw = *reinterpret_cast<const std::int32_t*>(list_obj + 0x1760);
    if (total_raw <= 0 || total_raw > 0xB00)
        return;
    const auto* raw_ids = reinterpret_cast<const std::uint16_t*>(list_obj + 0x160);

    const std::int32_t count = (*count_ptr < capacity) ? *count_ptr : capacity;
    const std::int32_t orig_sel = (saved_sel_ptr != nullptr) ? *saved_sel_ptr : -1;
    std::int32_t new_sel = -1;
    std::int32_t write = 0;
    bool hid_any = false;

    for (std::int32_t i = 0; i < count; ++i) {
        const std::uint32_t raw_idx = rows[i * 2];
        bool hide = false;
        if (raw_idx < static_cast<std::uint32_t>(total_raw)) {
            const std::uint16_t ability_id = raw_ids[raw_idx];
            if (engine().decide_visibility(kind_for_ability(ability_id), ability_id) == VisibilityDecision::Hide) {
                hide = true;
            }
        }
        if (hide) {
            hid_any = true;
            continue;
        }
        if (i == orig_sel)
            new_sel = write;
        if (write != i) {
            rows[write * 2] = rows[i * 2];
            rows[write * 2 + 1] = rows[i * 2 + 1];
        }
        ++write;
    }

    if (hid_any) {
        engine().increment_hook_hit("ability_list_filter");
        *count_ptr = write;
        if (saved_sel_ptr != nullptr && orig_sel >= 0 && orig_sel < count) {
            *saved_sel_ptr = new_sel;
        }
    }
}

std::uint32_t restricted_item_job(const std::uint8_t* item) noexcept
{
    if (!item || !engine().enabled()) return 0;
    const std::uint8_t* slots = nullptr;
    std::memcpy(&slots, item + 0x14D4, sizeof(slots));
    return slots ? engine().restricted_equipment_job(read_u16_le(slots), read_u16_le(item + 0x14B0)) : 0;
}

std::uint8_t __fastcall hook_compare_equipment(void* self, void*, const std::uint8_t* item) noexcept
{
    if (item != nullptr && engine().enabled()) {
        const ActiveSoul soul = engine().active_soul();
        if (soul.known) {
            const auto ov = ranged_slots::compare_eligibility_override(
                soul.job, soul.branch, soul.effective_level, read_u16_le(item + 0x14B0));
            if (ov != ranged_slots::EquipOverride::None)
                return ov == ranged_slots::EquipOverride::Allow ? 1u : 0u;
        }
    }
    return g_orig_compare_equipment(self, nullptr, item) && !restricted_item_job(item);
}

void __fastcall hook_tooltip_jobs(const std::uint8_t* self, void*, char* out, unsigned level,
                                  std::uint32_t jobs) noexcept
{
    const std::uint8_t* item = nullptr;
    std::memcpy(&item, self + 0x1C, sizeof(item));
    if (item != nullptr && engine().enabled()) {
        const std::uint8_t* slots = nullptr;
        std::memcpy(&slots, item + 0x14D4, sizeof(slots));
        const ActiveSoul soul = engine().active_soul();
        if (slots != nullptr && soul.known) {
            ranged_slots::adjust_tooltip_display(
                soul.job, soul.branch, soul.effective_level, read_u16_le(item + 0x14B0), level, jobs);
        }
    }
    const auto filtered = jobs & ~restricted_item_job(item);
    // A zero mask skips the entire line. Bit zero belongs to no job and
    // lets the native formatter emit just the level for a sole denied job.
    g_orig_tooltip_jobs(self, nullptr, out, level, jobs && !filtered ? 1u : filtered);
}

const char* __cdecl hook_item_job_label(int table, int job) noexcept
{
    if (table == 2 && job >= 1 && job <= 22) {
        const ActiveSoul s = engine().active_soul();
        if (s.known && s.job == static_cast<std::uint8_t>(job) && s.branch >= 1 && s.branch <= 3) {
            std::string abbr;
            if (engine().resolve_label(s.job, s.branch, false, abbr)) {
                std::snprintf(g_tls_job_short, sizeof(g_tls_job_short), "%s", abbr.c_str());
                engine().increment_hook_hit("item_job_label");
                return g_tls_job_short;
            }
        }
    }
    return g_orig_item_job(table, job);
}

// Fixed-layout adapters for the retail build validated at installation.
using MenuTextFn = int(__cdecl*)(int, int, const char*, unsigned, float, float, int);
using SearchSpriteFn = int(__fastcall*)(void*, void*, int, int, float, float, unsigned, int, int, int);
using SearchEncodeFn = int(__cdecl*)(const void*, std::uint8_t*);
using SearchDecodeFn = void*(__cdecl*)(const std::uint8_t*, std::uint8_t*, int);
MenuTextFn g_menu_text{};
SearchSpriteFn g_normal_sprite{}, g_master_sprite{};
SearchEncodeFn g_search_encode{};
SearchDecodeFn g_search_decode{};
JobLookupFn g_inspect_lookup{};
CallPatch g_normal_patch{}, g_master_patch{}, g_search_encode_patch{}, g_search_decode_patch{}, g_inspect_patch{};

bool visible_search_job(const std::uint8_t* row)
{
    return row && (read_u32_le(row) & 0x140) == 0x140 && !(read_u32_le(row + 48) & 0x4000);
}

int __cdecl encode_player_search(const void* filters, std::uint8_t* payload)
{
    const int result = g_search_encode(filters, payload);
    engine().begin_player_search();
    if (engine().enabled() && payload) {
        constexpr std::uint32_t capability = 0x43525901;
        std::memcpy(payload - 4, &capability, sizeof(capability));
    }
    return result;
}

void* __cdecl decode_player_search(const std::uint8_t* input, std::uint8_t* row, int flags)
{
    void* result = g_search_decode(input, row, flags);
    if (row) {
        const auto tag = read_u32_le(row + 20);
        if ((tag & 0xffffff00u) == 0x43525900u) {
            std::memset(row + 20, 0, 4);
            engine().record_search_soul(read_u32_le(row + 24), row[32], visible_search_job(row) ? static_cast<std::uint8_t>(tag) : 0);
        }
    }
    return result;
}

bool player_label(std::uint32_t actor, int job, bool search, bool full, std::string& out)
{
    const auto branch = engine().player_menu_branch(actor, job, search, GetTickCount64());
    return branch && engine().resolve_label(static_cast<std::uint8_t>(job), branch, full, out);
}

bool search_label(const std::uint8_t* row, int job, bool full, std::string& out)
{
    return visible_search_job(row) && row[32] == job && player_label(read_u32_le(row + 24), job, true, full, out);
}

template<bool Master>
int __fastcall draw_search_job(void* sprite, const std::uint8_t* row, int x, int y, float sx, float sy,
                              unsigned color, int center, int first, int count)
{
    std::string label;
    if (row && search_label(row, row[32], false, label))
        return g_menu_text(x, y, label.c_str(), color, sx * .75f, sy * .75f, 0);
    return (Master ? g_master_sprite : g_normal_sprite)(sprite, nullptr, x, y, sx, sy, color, center, first, count);
}
auto const draw_normal_job = &draw_search_job<false>;
auto const draw_master_job = &draw_search_job<true>;

__declspec(naked) void normal_search_sprite() {
    __asm { mov edx, ebp }
    __asm { jmp dword ptr [draw_normal_job] }
}
__declspec(naked) void master_search_sprite() {
    __asm { mov edx, edi }
    __asm { jmp dword ptr [draw_master_job] }
}

const char* __stdcall lookup_menu_job(const std::uint8_t* row, int table, int job, bool search)
{
    std::string label;
    // Examine's job bytes follow the checked actor ID by eight bytes in the
    // native inspect record. Search records carry their own ID and visibility.
    if (row && table == 18 && (search ? search_label(row, job, true, label)
                                     : player_label(read_u32_le(row - 8), job, false, true, label))) {
        std::snprintf(g_tls_job_full, sizeof(g_tls_job_full), "%s", label.c_str());
        return g_tls_job_full;
    }
    return (search ? g_orig_full_job1 : g_inspect_lookup)(table, job);
}

// Both native formatters hold the current record in ESI. Duplicate their
// cdecl arguments for the adapter and leave the originals for the caller.
__declspec(naked) void search_full_job() {
    __asm {
        push 1
        push dword ptr [esp + 12]
        push dword ptr [esp + 12]
        push esi
        call lookup_menu_job
        ret
    }
}
__declspec(naked) void inspect_full_job() {
    __asm {
        push 0
        push dword ptr [esp + 12]
        push dword ptr [esp + 12]
        push esi
        call lookup_menu_job
        ret
    }
}

// x86 naked thunks preserving __thiscall ECX and stack conventions cleanly.
__declspec(naked) void thunk_magic_row_name()
{
    __asm {
        pushad
        mov eax, [esp + 36]
        push eax
        call resolve_magic_row
        test eax, eax
        jz stock
        mov [esp + 28], eax
        popad
        ret 4
    stock:
        popad
        jmp dword ptr [g_orig_magic_name]
    }
}

__declspec(naked) void thunk_magic_desc()
{
    __asm {
        pushad
        mov eax, [esp + 36]
        push eax
        call resolve_magic_desc
        test eax, eax
        jz stock
        mov [esp + 28], eax
        popad
        ret 4
    stock:
        popad
        jmp dword ptr [g_orig_magic_desc]
    }
}

__declspec(naked) void thunk_magic_target()
{
    __asm {
        pushad
        mov eax, [esp + 36]
        push eax
        call resolve_magic_target
        test eax, eax
        jz stock
        mov [esp + 28], eax
        popad
        ret 4
    stock:
        popad
        jmp dword ptr [g_orig_magic_target]
    }
}

__declspec(naked) void thunk_ability_row_name()
{
    __asm {
        pushad
        mov eax, [esp + 36]
        push eax
        call resolve_ability_row
        test eax, eax
        jz stock
        mov [esp + 28], eax
        popad
        ret 4
    stock:
        popad
        jmp dword ptr [g_orig_ability_name]
    }
}

__declspec(naked) void thunk_ability_desc()
{
    __asm {
        pushad
        mov eax, [esp + 36]
        push eax
        call resolve_ability_desc
        test eax, eax
        jz stock
        mov [esp + 28], eax
        popad
        ret 4
    stock:
        popad
        jmp dword ptr [g_orig_ability_desc]
    }
}

__declspec(naked) void thunk_ability_target()
{
    __asm {
        pushad
        mov eax, [esp + 36]
        push eax
        call resolve_ability_target
        test eax, eax
        jz stock
        mov [esp + 28], eax
        popad
        ret 4
    stock:
        popad
        jmp dword ptr [g_orig_ability_target]
    }
}

__declspec(naked) void thunk_magic_list_blu_bypass()
{
    __asm {
        pushfd
        pushad
        push esi
        call should_bypass_magic_list_blu_check
        test al, al
        jnz add_row
        popad
        popfd
        cmp esi, 200h
        jmp dword ptr [g_magic_list_blu_check_resume]
    add_row:
        popad
        popfd
        jmp dword ptr [g_magic_list_add_row_resume]
    }
}

__declspec(naked) void thunk_menu_spell_range()
{
    __asm {
        pushfd
        pushad
        push edi
        call decide_menu_spell_range
        cmp al, 2
        je rejected
        test al, al
        jnz allowed
        popad
        popfd
        cmp edi, 200h
        jmp dword ptr [g_menu_spell_range_resume]
    allowed:
        popad
        popfd
        jmp dword ptr [g_menu_spell_success_resume]
    rejected:
        popad
        popfd
        jmp dword ptr [g_menu_spell_reject_resume]
    }
}

__declspec(naked) void thunk_ability_list_filter()
{
    __asm {
        pushad
        lea eax, [esp + 36]
        lea edx, [esp + 72]
        push edx
        push eax
        push ecx
        call compact_ability_menu_rows
        popad
        jmp dword ptr [g_orig_set_list_count]
    }
}

// ============================================================================
// Native FFXI Commands Menu ("menu    menuwind") — Status -> Soulspire -> Equipment
// ============================================================================
std::uint8_t* acquire_soulspire_menu_sprite(
    const std::uint8_t* const src_sprites[::soulspire::native::kCommandsSourceSpriteCount]) noexcept
{
    using namespace ::soulspire::native;
    if (src_sprites == nullptr || src_sprites[0] == nullptr) return nullptr;
    const std::uint8_t* status_node0 = nullptr;
    const std::uint8_t* status_tile0 = nullptr;
    if (!sprite_list_tile_at(src_sprites[0], 0, status_node0, status_tile0)) return nullptr;

    std::lock_guard lock(g_commands_menu_mutex);
    if (g_last_commands_sprite_bank < kMaxCommandsSpriteBanks &&
        g_commands_sprite_banks[g_last_commands_sprite_bank] != nullptr &&
        g_commands_sprite_banks[g_last_commands_sprite_bank]->active &&
        commands_sprite_bank_key_matches(g_commands_sprite_banks[g_last_commands_sprite_bank]->key, src_sprites, status_tile0)) {
        return g_commands_sprite_banks[g_last_commands_sprite_bank]->sprite;
    }
    for (std::size_t i = 0; i < kMaxCommandsSpriteBanks; ++i) {
        if (g_commands_sprite_banks[i] != nullptr &&
            g_commands_sprite_banks[i]->active &&
            commands_sprite_bank_key_matches(g_commands_sprite_banks[i]->key, src_sprites, status_tile0)) {
            g_last_commands_sprite_bank = i;
            return g_commands_sprite_banks[i]->sprite;
        }
    }
    for (std::size_t i = 0; i < kMaxCommandsSpriteBanks; ++i) {
        if (g_commands_sprite_banks[i] == nullptr) {
            auto fresh = std::unique_ptr<SoulspireMenuSpriteBank>(new (std::nothrow) SoulspireMenuSpriteBank{});
            if (fresh == nullptr) break;
            if (!synthesize_soulspire_menu_sprite(*fresh, src_sprites)) break;
            std::uint8_t* sp = fresh->sprite;
            g_commands_sprite_banks[i] = std::move(fresh);
            g_last_commands_sprite_bank = i;
            return sp;
        }
    }
    return nullptr;
}

bool inject_commands_menu_entry_impl(std::uint8_t* prim) noexcept
{
    using namespace ::soulspire::native;
    if (prim == nullptr) return false;
    std::uint8_t* menu_data = nullptr;
    std::memcpy(&menu_data, prim + 0x04, sizeof(menu_data));
    if (!is_commands_menu_form(menu_data)) return false;

    if (g_orig_ffxi_new == nullptr || g_orig_btn_ctor == nullptr ||
        g_orig_btn_init == nullptr || g_orig_btn_recalc_rect == nullptr ||
        g_orig_btn_update_sprite == nullptr || g_orig_btn_set_state == nullptr ||
        g_orig_list_push_back == nullptr || g_orig_frame_update_box == nullptr) {
        return false;
    }

    std::uint8_t* frame = nullptr;
    std::uint8_t* existing_btn16 = nullptr;
    std::uint8_t* shifted_buttons[16]{};
    std::size_t shifted_count = 0;
    std::size_t total_button_count = 0;
    const std::uint8_t* src_sprites[kCommandsSourceSpriteCount]{};

    std::uint8_t* node = nullptr;
    std::memcpy(&node, prim + 0x14, sizeof(node));
    std::uint32_t guard = 0;
    while (node != nullptr && guard < 128u) {
        ++guard;
        if (node[0x14] == 0) {
            std::uint8_t* elem = nullptr;
            std::memcpy(&elem, node + 0x10, sizeof(elem));
            if (elem != nullptr) {
                std::int16_t elem_type = -1;
                std::memcpy(&elem_type, elem, sizeof(elem_type));
                if (elem_type == 0 && frame == nullptr) {
                    frame = elem;
                } else if (elem_type == 1) {
                    ++total_button_count;
                    std::int16_t btn_id = 0;
                    std::memcpy(&btn_id, elem + 0x3A, sizeof(btn_id));
                    if (btn_id == kCommandsSoulspireButtonId) {
                        existing_btn16 = elem;
                    } else {
                        if (is_commands_shifted_row_button(btn_id) && shifted_count < 16u) {
                            shifted_buttons[shifted_count++] = elem;
                        }
                        for (std::size_t s = 0; s < kCommandsSourceSpriteCount; ++s) {
                            if (btn_id == kCommandsSourceButtonIds[s]) {
                                const std::uint8_t* sp = nullptr;
                                std::memcpy(&sp, elem + 0x04, sizeof(sp));
                                src_sprites[s] = sp;
                            }
                        }
                    }
                }
            }
        }
        std::uint8_t* next = nullptr;
        std::memcpy(&next, node + 0x00, sizeof(next));
        node = next;
    }

    // Fail-closed guard against [client] singlemenu=1 (27-button combined menuwind where ID 16 = Missions).
    if (total_button_count > static_cast<std::size_t>(kCommandsExpandedButtonCount)) {
        return false;
    }

    std::uint8_t* soulspire_sprite = acquire_soulspire_menu_sprite(src_sprites);
    if (soulspire_sprite == nullptr) return false;

    std::int16_t origin_x = 0, origin_y = 0;
    std::memcpy(&origin_x, prim + 0x52, sizeof(origin_x));
    std::memcpy(&origin_y, prim + 0x54, sizeof(origin_y));
    const std::uint8_t use_scale = prim[0x99];

    if (frame != nullptr) {
        std::uint8_t* frame_data = nullptr;
        std::memcpy(&frame_data, frame + 0x30, sizeof(frame_data));
        std::uint8_t* frame_res = nullptr;
        if (frame_data != nullptr) std::memcpy(&frame_res, frame_data, sizeof(frame_res));
        if (frame_res != nullptr) {
            std::int16_t res_h = 0;
            std::memcpy(&res_h, frame_res + 0x0C, sizeof(res_h));
            if (res_h > kCommandsExpandedFrameH) return false;
            if (res_h == kCommandsVanillaFrameH) {
                res_h = kCommandsExpandedFrameH;
                std::memcpy(frame_res + 0x0C, &res_h, sizeof(res_h));
            }
            if (use_scale == 0) {
                std::int16_t scr_h = 0;
                std::memcpy(&scr_h, frame + 0x24, sizeof(scr_h));
                if (scr_h == kCommandsVanillaFrameH) {
                    scr_h = kCommandsExpandedFrameH;
                    std::memcpy(frame + 0x24, &scr_h, sizeof(scr_h));
                }
            }
            g_orig_frame_update_box(frame, nullptr, use_scale);
            std::int16_t frame_y = 0, frame_h = 0;
            std::memcpy(&frame_y, frame + 0x1C, sizeof(frame_y));
            std::memcpy(&frame_h, frame + 0x24, sizeof(frame_h));
            const std::int16_t new_bottom = static_cast<std::int16_t>(frame_y + frame_h);
            std::memcpy(prim + 0x40, &new_bottom, sizeof(new_bottom));
            std::memcpy(prim + 0x48, &new_bottom, sizeof(new_bottom));
        }
    }

    for (std::size_t i = 0; i < shifted_count; ++i) {
        std::uint8_t* btn = shifted_buttons[i];
        std::int16_t btn_id = 0, rel_top = 0, rel_bottom = 0;
        std::memcpy(&btn_id, btn + 0x3A, sizeof(btn_id));
        std::memcpy(&rel_top, btn + 0x34, sizeof(rel_top));
        std::memcpy(&rel_bottom, btn + 0x38, sizeof(rel_bottom));
        const std::int16_t vanilla_y = commands_vanilla_row_y(btn_id);
        if (vanilla_y >= 0 && rel_top == vanilla_y) {
            rel_top = static_cast<std::int16_t>(rel_top + kCommandsRowPitchPx);
            rel_bottom = static_cast<std::int16_t>(rel_bottom + kCommandsRowPitchPx);
            std::memcpy(btn + 0x34, &rel_top, sizeof(rel_top));
            std::memcpy(btn + 0x38, &rel_bottom, sizeof(rel_bottom));
            g_orig_btn_recalc_rect(btn, nullptr, static_cast<std::int32_t>(origin_x), static_cast<std::int32_t>(origin_y), use_scale);
        }
    }

    if (existing_btn16 == nullptr) {
        void* raw = g_orig_ffxi_new(0x60u);
        if (raw == nullptr) return false;
        std::uint8_t* btn16 = static_cast<std::uint8_t*>(g_orig_btn_ctor(raw, nullptr, prim));
        if (btn16 == nullptr) {
            if (g_orig_ffxi_delete != nullptr) g_orig_ffxi_delete(raw);
            return false;
        }
        std::int16_t btn_count = 0;
        std::memcpy(&btn_count, prim + 0x58, sizeof(btn_count));
        ++btn_count;
        std::memcpy(prim + 0x58, &btn_count, sizeof(btn_count));

        g_orig_btn_init(btn16, nullptr, &g_soulspire_btn_data);
        std::memcpy(btn16 + 0x08, &soulspire_sprite, sizeof(soulspire_sprite));
        btn16[0x48] = 0;
        g_orig_btn_recalc_rect(btn16, nullptr, static_cast<std::int32_t>(origin_x), static_cast<std::int32_t>(origin_y), use_scale);
        g_orig_btn_update_sprite(btn16, nullptr, use_scale);
        g_orig_btn_set_state(btn16, nullptr, kCommandsButtonStateEnabled);
        g_orig_list_push_back(prim + 0x14, nullptr, btn16);
        engine().increment_hook_hit("menuwind_restore_cached");
    } else {
        std::memcpy(existing_btn16 + 0x08, &soulspire_sprite, sizeof(soulspire_sprite));
        std::memcpy(existing_btn16 + 0x04, &soulspire_sprite, sizeof(soulspire_sprite));
        existing_btn16[0x48] = 0;
        g_orig_btn_recalc_rect(existing_btn16, nullptr, static_cast<std::int32_t>(origin_x), static_cast<std::int32_t>(origin_y), use_scale);
        g_orig_btn_update_sprite(existing_btn16, nullptr, use_scale);
        std::uint32_t cur_state = 0;
        std::memcpy(&cur_state, existing_btn16 + 0x10, sizeof(cur_state));
        if (cur_state == kCommandsButtonStatePressed) {
            g_orig_btn_set_state(existing_btn16, nullptr, kCommandsButtonStateEnabled);
        }
    }

    g_active_menuwind_data.store(menu_data, std::memory_order_release);
    g_commands_ever_injected.store(true, std::memory_order_release);
    g_commands_injected.store(1u, std::memory_order_release);
    return true;
}

void __stdcall on_menuwind_before_restore_cursor(std::uint8_t* prim) noexcept
{
    if (!engine().enabled() || prim == nullptr) return;
    __try {
        inject_commands_menu_entry_impl(prim);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

std::int32_t __stdcall resolve_menuwind_next_button_hook(
    const std::uint8_t* menu_data,
    std::int32_t cur_btn,
    std::int32_t dir_key) noexcept
{
    if (!engine().enabled() || menu_data == nullptr) return 0;
    if (menu_data != g_active_menuwind_data.load(std::memory_order_acquire)) return 0;
    const bool injected = g_commands_injected.load(std::memory_order_acquire) != 0;
    const std::int16_t override_btn = ::soulspire::native::resolve_commands_menu_next_button(
        static_cast<std::int16_t>(cur_btn), static_cast<std::int16_t>(dir_key), injected);
    if (override_btn > 0) {
        engine().increment_hook_hit("menuwind_next_button");
        return static_cast<std::int32_t>(override_btn);
    }
    return 0;
}

std::uint8_t __stdcall handle_menuwind_key_item(
    std::uint8_t* menuwind,
    std::int32_t key,
    std::int32_t btn_id) noexcept
{
    using namespace ::soulspire::native;
    if (!engine().enabled()) return 0;
    if (key != kCommandsKeyConfirm || btn_id != kCommandsSoulspireButtonId) return 0;
    if (g_commands_injected.load(std::memory_order_acquire) == 0) return 0;

    if (g_orig_play_confirm_sound != nullptr) {
        g_orig_play_confirm_sound();
    }
    if (menuwind != nullptr && g_orig_close_menu != nullptr && g_menu_manager_instance != nullptr) {
        std::uint8_t* prim = nullptr;
        std::memcpy(&prim, menuwind + 0x08, sizeof(prim));
        if (prim != nullptr) {
            g_orig_close_menu(g_menu_manager_instance, nullptr, prim, 1);
        }
    }
    engine().increment_hook_hit("menuwind_key_item");
    engine().request_open_core();
    return 1;
}

__declspec(naked) void thunk_menuwind_restore_cursor()
{
    __asm {
        pushad
        push ecx
        call on_menuwind_before_restore_cursor
        popad
        jmp dword ptr [g_orig_restore_saved_cursor]
    }
}

__declspec(naked) void thunk_menuwind_next_button()
{
    __asm {
        pushad
        movsx eax, word ptr [esp + 40]
        movsx edx, word ptr [esp + 36]
        push eax
        push edx
        push ecx
        call resolve_menuwind_next_button_hook
        test eax, eax
        jz stock
        mov [esp + 28], eax
        popad
        ret 8
    stock:
        popad
        jmp dword ptr [g_orig_get_next_button]
    }
}

__declspec(naked) void thunk_menuwind_key_item()
{
    __asm {
        pushad
        movsx eax, word ptr [esp + 40]
        movsx edx, word ptr [esp + 36]
        push eax
        push edx
        push ecx
        call handle_menuwind_key_item
        test al, al
        jz stock
        popad
        ret 8
    stock:
        popad
        movsx eax, word ptr [esp + 4]
        jmp dword ptr [g_menuwind_key_item_resume]
    }
}

// ============================================================================
// Phase D — Native Weapon Equipment & 3D Presentation Hooks (#22, #25-#27, #32-#35)
// ============================================================================

std::uint8_t __stdcall soul_allows_sub_weapon(const std::uint8_t* sub_item_res, const std::uint8_t* stack_frame) noexcept
{
    if (!engine().enabled() || sub_item_res == nullptr || stack_frame == nullptr)
        return 0;
    const ActiveSoul soul = engine().active_soul();
    if (soul.known && ranged_slots::allows_sub_weapon_equip(
            soul.job, soul.branch, soul.effective_level, read_u16_le(sub_item_res))) {
        engine().increment_hook_hit("sub_weapon_equip");
        return 1;
    }
    if (g_orig_get_inv_item == nullptr || g_orig_get_item_res == nullptr || g_item_res_mgr_slot == nullptr)
        return 0;
    if (!engine().has_weapon_rules_for_active())
        return 0;

    const std::uint8_t main_slot = stack_frame[0x10];
    if (main_slot == 0 || main_slot == 0xFFu)
        return 0;
    const std::uint32_t main_container = read_u32_le(stack_frame + 0x18);
    const std::uint8_t* main_inv = g_orig_get_inv_item(main_container, static_cast<std::uint32_t>(main_slot));
    if (main_inv == nullptr)
        return 0;
    const std::uint16_t main_item_id = read_u16_le(main_inv);
    if (main_item_id == 0)
        return 0;
    void* res_mgr = *g_item_res_mgr_slot;
    if (res_mgr == nullptr)
        return 0;
    const std::uint8_t* main_res = g_orig_get_item_res(res_mgr, nullptr, static_cast<std::uint32_t>(main_item_id));
    if (main_res == nullptr)
        return 0;

    const std::uint16_t main_skill = read_u16_le(main_res + 0x10);
    const std::uint16_t sub_item_id = read_u16_le(sub_item_res);
    const std::uint16_t sub_skill = read_u16_le(sub_item_res + 0x10);
    if (engine().allows_sub_weapon(main_skill, main_item_id, sub_skill, sub_item_id)) {
        engine().increment_hook_hit("sub_weapon_equip");
        return 1;
    }
    return 0;
}

__declspec(naked) void thunk_sub_weapon_equip()
{
    __asm {
        pushfd
        pushad
        lea eax, [esp + 36]
        push eax
        push esi
        call soul_allows_sub_weapon
        test al, al
        jz stock
        popad
        popfd
        jmp dword ptr [g_sub_weapon_allow_resume]
    stock:
        popad
        popfd
        push 0x8b
        jmp dword ptr [g_sub_weapon_deny_resume]
    }
}

std::uint8_t __stdcall soul_allows_dual_2h_menu_item(std::uint32_t item_id) noexcept
{
    if (!engine().enabled() || item_id == 0 || item_id > 0xFFFFu)
        return 0;
    if (g_item_res_mgr_slot == nullptr || g_orig_get_item_res == nullptr)
        return 0;
    if (!engine().has_weapon_rules_for_active())
        return 0;
    void* res_mgr = *g_item_res_mgr_slot;
    if (res_mgr == nullptr)
        return 0;
    const std::uint8_t* sub_res = g_orig_get_item_res(res_mgr, nullptr, item_id);
    if (sub_res == nullptr)
        return 0;
    const std::uint16_t sub_skill = read_u16_le(sub_res + 0x10);
    if (engine().allows_dual_2h_menu_item(sub_skill, static_cast<std::uint16_t>(item_id))) {
        engine().increment_hook_hit("sub_menu_filter");
        return 1;
    }
    return 0;
}

// A call is usable only if it is the sole direct call to the known target
// inside the independently identified Equipment routine.
std::uintptr_t unique_call_to(std::uintptr_t begin, std::uintptr_t end, std::uintptr_t target)
{
    std::uintptr_t result = 0;
    for (auto at = begin; at + 5 <= end; ++at) {
        if (*reinterpret_cast<const std::uint8_t*>(at) != 0xE8 || at + 5 + scan::operand(at, 1) != target)
            continue;
        if (result)
            return 0;
        result = at;
    }
    return result;
}

void __fastcall hook_equipment_sort(std::uint8_t* store, void* edx, int mask, int key, int arg, int flag)
{
    g_orig_equipment_sort(store, edx, mask, key, arg, flag);
    if (mask != 4 || key != 2 || arg != 0x12 || flag != 0 || !engine().enabled())
        return;
    const auto soul = engine().active_soul();
    if (soul.known && ranged_slots::is_spellfletcher(soul.job, soul.branch, soul.effective_level) &&
        scroll_menu::include_scrolls(store, g_item_table_offset, engine().ranged_equipment()))
        engine().increment_hook_hit("sub_menu_filter");
}

std::uint8_t __stdcall soul_classify_menu_candidate(std::uint32_t item_id, std::uint32_t mask) noexcept
{
    if (!engine().enabled() || (mask != 1u && mask != 2u && mask != 4u && mask != 8u))
        return static_cast<std::uint8_t>(ranged_slots::MenuFilterAction::Stock);
    const std::uint32_t slot = mask == 1u ? 0u : mask == 2u ? 1u : mask == 4u ? 2u : 3u;
    const auto item = static_cast<std::uint16_t>(item_id);
    const bool allowed = engine().allows_equipment_slot(slot, item);
    const ActiveSoul soul = engine().active_soul();
    if (!soul.known)
        return static_cast<std::uint8_t>(allowed ? ranged_slots::MenuFilterAction::Stock : ranged_slots::MenuFilterAction::Deny);
    return static_cast<std::uint8_t>(ranged_slots::classify_menu_candidate(
        soul.job, soul.branch, soul.effective_level, item, mask, allowed));
}

__declspec(naked) void thunk_sub_menu_filter()
{
    __asm {
        pushfd
        pushad
        push eax
        movzx ecx, di
        push ecx
        call soul_classify_menu_candidate
        cmp al, 2
        je allow_direct
        test al, al
        jz deny_item
        popad
        popfd
        test [esi - 0x0C], eax
        jnz allow_item
        cmp eax, 2
        jne skip_item
        test dword ptr [esi - 0x0C], 1
        jz skip_item
        pushfd
        pushad
        movzx eax, di
        push eax
        call soul_allows_dual_2h_menu_item
        test al, al
        jz deny_item
    allow_direct:
        popad
        popfd
    allow_item:
        jmp dword ptr [g_sub_menu_allow_resume]
    deny_item:
        popad
        popfd
    skip_item:
        jmp dword ptr [g_sub_menu_skip_resume]
    }
}

std::uint8_t __stdcall soul_allows_2h_main_with_sub(const std::uint8_t* main_res, const std::uint8_t* sub_res) noexcept
{
    if (!engine().enabled() || main_res == nullptr || sub_res == nullptr)
        return 0;
    const std::uint16_t main_item_id = read_u16_le(main_res);
    const std::uint16_t sub_item_id = read_u16_le(sub_res);
    const ActiveSoul soul = engine().active_soul();
    if (soul.known && ranged_slots::allows_main_with_sub_equip(
            soul.job, soul.branch, soul.effective_level, main_item_id, sub_item_id)) {
        engine().increment_hook_hit("sub_2h_main_equip");
        return 1;
    }
    const std::uint16_t main_skill = read_u16_le(main_res + 0x10);
    const std::uint16_t sub_skill = read_u16_le(sub_res + 0x10);
    if (engine().allows_2h_main_with_sub(main_skill, main_item_id, sub_skill, sub_item_id)) {
        engine().record_local_equipped_weapons(main_item_id, main_skill, sub_item_id, sub_skill);
        engine().increment_hook_hit("sub_2h_main_equip");
        return 1;
    }
    return 0;
}

__declspec(naked) void thunk_sub_2h_main_equip()
{
    __asm {
        pushfd
        pushad
        push esi
        push edi
        call soul_allows_2h_main_with_sub
        test al, al
        jz stock
        popad
        popfd
        jmp dword ptr [g_sub_2h_main_allow_resume]
    stock:
        popad
        popfd
        push 0x99
        jmp dword ptr [g_sub_2h_main_deny_resume]
    }
}

std::uint8_t __fastcall hook_can_equip_in_slot(
    void* self, void*, const std::uint8_t* parsed_item, std::uint32_t equip_slot) noexcept
{
    if (g_orig_can_equip_in_slot == nullptr)
        return 0;
    ranged_slots::CanEquipPlan plan{};
    if (parsed_item != nullptr && engine().enabled()) {
        const std::uint16_t item_id = read_u16_le(parsed_item + 0x14B0);
        const bool allowed = engine().allows_equipment_slot(equip_slot, item_id);
        if (!allowed)
            return 0;
        const ActiveSoul soul = engine().active_soul();
        if (soul.known) {
            if (ranged_slots::is_direct_usable_equip(soul.job, soul.branch, soul.effective_level, item_id, equip_slot)) {
                engine().increment_hook_hit("can_equip_in_slot");
                return 1;
            }
            const std::uint8_t* slots_ptr = nullptr;
            std::memcpy(&slots_ptr, parsed_item + 0x14D4, sizeof(slots_ptr));
            plan = ranged_slots::plan_can_equip(
                soul.job, soul.branch, soul.effective_level, item_id, equip_slot, allowed,
                slots_ptr != nullptr, slots_ptr != nullptr ? read_u16_le(slots_ptr) : 0u);
            if (plan.decision == ranged_slots::CanEquipDecision::Deny)
                return 0;
            if (plan.decision == ranged_slots::CanEquipDecision::Allow) {
                engine().increment_hook_hit("can_equip_in_slot");
                return 1;
            }
        }
    }
    if (g_orig_can_equip_in_slot(self, nullptr, parsed_item, equip_slot) != 0)
        return 1;
    if (parsed_item != nullptr && plan.decision == ranged_slots::CanEquipDecision::CheckSourceSlot)
        return g_orig_can_equip_in_slot(self, nullptr, parsed_item, plan.source_slot);
    if (!engine().enabled() || equip_slot != 1u || parsed_item == nullptr)
        return 0;
    if (g_orig_can_equip_in_slot(self, nullptr, parsed_item, 0u) == 0)
        return 0;
    const std::uint16_t sub_item_id = read_u16_le(parsed_item + 0x14B0);
    const std::uint16_t* skill_ptr = nullptr;
    std::memcpy(&skill_ptr, parsed_item + 0x14E4, sizeof(skill_ptr));
    if (skill_ptr == nullptr)
        return 0;
    if (engine().allows_dual_2h_menu_item(*skill_ptr, sub_item_id)) {
        engine().increment_hook_hit("can_equip_in_slot");
        return 1;
    }
    return 0;
}

bool safe_read_actor_server_id(const std::uint8_t* actor, std::uint32_t& out_actor_id) noexcept
{
    out_actor_id = 0;
    if (actor == nullptr)
        return false;
    __try {
        const std::uint8_t* ent = nullptr;
        std::memcpy(&ent, actor + 0x70, sizeof(ent));
        if (ent == nullptr)
            return false;
        std::memcpy(&out_actor_id, ent + 0x78, sizeof(out_actor_id));
        return out_actor_id != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_actor_id = 0;
        return false;
    }
}

void clear_weapon_meshes_for_actor(void* actor, bool bow = false) noexcept
{
    if (actor == nullptr)
        return;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    std::uint32_t count = 0;
    for (auto& e : g_sub_offhand_meshes) {
        if (e.actor == actor && (e.bow_owner != 0) == bow) {
            e = {};
        } else if (e.mesh != nullptr) {
            ++count;
        }
    }
    g_sub_offhand_mesh_count.store(count, std::memory_order_release);
}

void clear_all_sub_offhand_meshes() noexcept
{
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (auto& e : g_sub_offhand_meshes)
        e = {};
    g_sub_offhand_mesh_count.store(0u, std::memory_order_release);
}

void invalidate_sub_offhand_holstered_cache_for_actor(void* actor) noexcept
{
    if (actor == nullptr)
        return;
    if (g_sub_offhand_mesh_count.load(std::memory_order_acquire) == 0u)
        return;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (auto& e : g_sub_offhand_meshes) {
        if (e.actor == actor)
            e.holstered_cache = {};
    }
}

void note_sub_offhand_engaged(void* model_part, void* mesh) noexcept
{
    if (model_part == nullptr || mesh == nullptr)
        return;
    if (g_sub_offhand_mesh_count.load(std::memory_order_acquire) == 0u)
        return;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (auto& e : g_sub_offhand_meshes) {
        if (e.model_part == model_part && e.mesh == mesh) {
            e.holstered_cache.settle_frames = 0u;
            return;
        }
    }
}

bool load_sub_offhand_holstered_cache(void* model_part, void* mesh, HolsteredCrossCache& out_cache) noexcept
{
    if (model_part == nullptr || mesh == nullptr)
        return false;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (const auto& e : g_sub_offhand_meshes) {
        if (e.model_part == model_part && e.mesh == mesh) {
            out_cache = e.holstered_cache;
            return true;
        }
    }
    return false;
}

void store_sub_offhand_holstered_cache(void* model_part, void* mesh, const HolsteredCrossCache& cache) noexcept
{
    if (model_part == nullptr || mesh == nullptr)
        return;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (auto& e : g_sub_offhand_meshes) {
        if (e.model_part == model_part && e.mesh == mesh) {
            e.holstered_cache = cache;
            return;
        }
    }
}

bool compute_weapon_pose_in_basis(const float* src_mat, const float* basis_mat, const float* origin_t,
                                  float out_rel[3], float out_shaft[3]) noexcept
{
    if (src_mat == nullptr || basis_mat == nullptr || origin_t == nullptr)
        return false;
    auto dot3 = [](const float a[3], const float b[3]) noexcept -> float {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    auto norm3 = [](const float in[3], float out[3]) noexcept -> bool {
        if (!std::isfinite(in[0]) || !std::isfinite(in[1]) || !std::isfinite(in[2]))
            return false;
        const float l2 = in[0] * in[0] + in[1] * in[1] + in[2] * in[2];
        if (l2 < 1e-8f || !std::isfinite(l2))
            return false;
        const float inv = 1.0f / std::sqrt(l2);
        out[0] = in[0] * inv;
        out[1] = in[1] * inv;
        out[2] = in[2] * inv;
        return true;
    };
    float ux[3]{}, uy[3]{}, uz_raw[3]{}, uz[3]{};
    if (!norm3(basis_mat + 0, ux) || !norm3(basis_mat + 4, uy))
        return false;
    uz_raw[0] = ux[1] * uy[2] - ux[2] * uy[1];
    uz_raw[1] = ux[2] * uy[0] - ux[0] * uy[2];
    uz_raw[2] = ux[0] * uy[1] - ux[1] * uy[0];
    if (!norm3(uz_raw, uz))
        return false;

    const float* t = src_mat + 12;
    if (!std::isfinite(t[0]) || !std::isfinite(t[1]) || !std::isfinite(t[2]) ||
        !std::isfinite(origin_t[0]) || !std::isfinite(origin_t[1]) || !std::isfinite(origin_t[2]))
        return false;
    const float rel[3] = {t[0] - origin_t[0], t[1] - origin_t[1], t[2] - origin_t[2]};
    out_rel[0] = dot3(rel, ux);
    out_rel[1] = dot3(rel, uy);
    out_rel[2] = dot3(rel, uz);

    int shaft_idx = 0;
    float best_y = -1.0f;
    for (int r = 0; r < 3; ++r) {
        const float* row = src_mat + (r * 4);
        if (!std::isfinite(row[0]) || !std::isfinite(row[1]) || !std::isfinite(row[2]))
            return false;
        const float ay = std::fabs(dot3(row, uy));
        if (ay > best_y) {
            best_y = ay;
            shaft_idx = r;
        }
    }
    const float* sr = src_mat + (shaft_idx * 4);
    float s[3]{};
    if (!norm3(sr, s))
        return false;
    if (dot3(s, uy) < 0.0f) {
        s[0] = -s[0];
        s[1] = -s[1];
        s[2] = -s[2];
    }
    out_shaft[0] = dot3(s, ux);
    out_shaft[1] = dot3(s, uy);
    out_shaft[2] = dot3(s, uz);
    return true;
}

bool has_registered_sub_offhand_mesh_for_model_part(void* model_part) noexcept
{
    if (model_part == nullptr)
        return false;
    if (g_sub_offhand_mesh_count.load(std::memory_order_acquire) == 0u)
        return false;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (const auto& e : g_sub_offhand_meshes) {
        if (!e.bow_owner && e.model_part == model_part && e.mesh != nullptr)
            return true;
    }
    return false;
}

bool safe_read_actor_status(const std::uint8_t* actor, std::uint32_t& out_status) noexcept
{
    out_status = 0;
    if (actor == nullptr)
        return false;
    __try {
        const std::uint8_t* ent = nullptr;
        std::memcpy(&ent, actor + 0x70, sizeof(ent));
        if (ent == nullptr)
            return false;
        std::memcpy(&out_status, ent + 0x170, sizeof(out_status));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_status = 0;
        return false;
    }
}

void safe_mark_sub_weapon_bone_active(void* model_part) noexcept
{
    if (model_part == nullptr || g_orig_lookup_bone_index == nullptr)
        return;
    __try {
        std::uint8_t* active_bones = nullptr;
        std::memcpy(&active_bones, reinterpret_cast<const std::uint8_t*>(model_part) + 0x1Cu, sizeof(active_bones));
        if (active_bones == nullptr)
            return;
        if ((active_bones[0] & 0x80u) == 0u)
            active_bones[0] = 0x80u;
        const std::uint32_t idx_sub = g_orig_lookup_bone_index(model_part, nullptr, kSk2TagSubWeaponBone) & 0xFFu;
        if (idx_sub > 0u && idx_sub < 256u)
            active_bones[idx_sub] = 0x80u;
        const std::uint32_t idx_spine = g_orig_lookup_bone_index(model_part, nullptr, kSk2TagSpineBone) & 0xFFu;
        if (idx_spine > 0u && idx_spine < 256u)
            active_bones[idx_spine] = 0x80u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

std::uint32_t __fastcall hook_model_part_mark_sub_bone(void* model_part, void* edx, std::int32_t bone_tag) noexcept
{
    // When a Berserker Dual-2H sub weapon is attached to this model_part, its OS2 mesh was resolved
    // from the Main FTABLE namespace (referencing 0x72), so no mesh's boneTable references 0x7A.
    // Mark 0x7A active here right before CXiModelPart::Update propagates parent bone flags so
    // UpdateSkeleton computes boneMatrices[0x7A] every frame identically to a 1H offhand weapon.
    if (engine().enabled() && model_part != nullptr &&
        has_registered_sub_offhand_mesh_for_model_part(model_part)) {
        safe_mark_sub_weapon_bone_active(model_part);
    }
    return g_orig_lookup_bone_index != nullptr
        ? g_orig_lookup_bone_index(model_part, edx, bone_tag)
        : 0u;
}

void register_weapon_mesh(void* actor, void* model_part, void* mesh) noexcept
{
    if (actor == nullptr || model_part == nullptr || mesh == nullptr)
        return;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    SubOffhandMeshEntry* free_slot = nullptr;
    std::uint32_t count = 0;
    bool exists = false;
    for (auto& e : g_sub_offhand_meshes) {
        if (e.model_part == model_part && e.mesh == mesh) {
            e.actor = actor;
            e.bow_owner = g_tls_bow_owner;
            exists = true;
        }
        if (e.mesh != nullptr) {
            ++count;
        } else if (free_slot == nullptr) {
            free_slot = &e;
        }
    }
    if (!exists && free_slot != nullptr) {
        free_slot->actor = actor;
        free_slot->bow_owner = g_tls_bow_owner;
        free_slot->model_part = model_part;
        free_slot->mesh = mesh;
        ++count;
    }
    g_sub_offhand_mesh_count.store(count, std::memory_order_release);
}

bool find_weapon_actor(void* model_part, void* mesh, void*& out_actor, std::uint32_t& bow_owner) noexcept
{
    out_actor = nullptr;
    if (model_part == nullptr || mesh == nullptr)
        return false;
    if (g_sub_offhand_mesh_count.load(std::memory_order_acquire) == 0u)
        return false;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (const auto& e : g_sub_offhand_meshes) {
        if (e.model_part == model_part && e.mesh == mesh) {
            out_actor = e.actor;
            bow_owner = e.bow_owner;
            return true;
        }
    }
    return false;
}

std::uint32_t __stdcall soul_resolve_pc_sub_model_table_slot(const std::uint8_t* actor, std::uint32_t look_word) noexcept
{
    if (!engine().enabled())
        return 7u;
    const std::uint16_t sub_model_id = static_cast<std::uint16_t>(look_word & 0x0FFFu);
    std::uint32_t actor_id = 0;
    if (!safe_read_actor_server_id(actor, actor_id))
        return 7u;
    if (engine().authorizes_sub_main_namespace(actor_id, sub_model_id, GetTickCount64())) {
        engine().increment_hook_hit("pc_sub_model_resolve");
        return 6u;
    }
    return 7u;
}

std::uintptr_t __stdcall flintlock_ranged_table_offset(std::uint32_t race, std::uint32_t look_word) noexcept
{
    constexpr std::uintptr_t ranged_offset = 8u * sizeof(flintlock::ModelGroups);
    const auto model = look_word & 0x0fffu;
    if (!g_pc_look_tables || race > 8 || model < flintlock::first_pair ||
        model >= flintlock::first_pair + flintlock::pair_count)
        return ranged_offset;
    const auto* stock = g_pc_look_tables[race];
    if (!stock || stock[8][0].count != flintlock::first_pair)
        return ranged_offset;
    const auto* groups = g_flintlock_tables.select(stock[8][0].base, model, g_flintlock_pair_assets);
    return groups ? reinterpret_cast<std::uintptr_t>(groups) - reinterpret_cast<std::uintptr_t>(stock) : ranged_offset;
}

__declspec(naked) void thunk_pc_sub_model_resolve()
{
    __asm {
        cmp ebp, 8
        jne check_sub
        lea ecx, [ebp + ebp*2]
        shl ecx, 4
        pushfd
        push eax
        push edx
        push ebx
        push edx
        call flintlock_ranged_table_offset
        mov ecx, eax
        pop edx
        pop eax
        popfd
        jmp dword ptr [g_pc_sub_model_resume]
    check_sub:
        cmp ebp, 7
        jne stock
        pushfd
        push eax
        push edx
        push ebx
        push edi
        call soul_resolve_pc_sub_model_table_slot
        mov ecx, eax
        pop edx
        pop eax
        popfd
        lea ecx, [ecx + ecx*2]
        shl ecx, 4
        jmp dword ptr [g_pc_sub_model_resume]
    stock:
        lea ecx, [ebp + ebp*2]
        shl ecx, 4
        jmp dword ptr [g_pc_sub_model_resume]
    }
}

void __fastcall hook_attach_equip_model(
    void* actor, void* edx, void* res_handle, std::uint32_t slot_and_model, std::uint32_t actor_gen, std::uint8_t flag)
{
    const std::uint32_t slot = (slot_and_model >> 12u) & 0x0Fu;

    if (engine().enabled() && actor != nullptr && (slot == 6u || slot == 7u)) {
        std::uint32_t actor_id = 0;
        const bool have_actor_id = safe_read_actor_server_id(static_cast<const std::uint8_t*>(actor), actor_id);
        const std::uint64_t now_ms = GetTickCount64();

        // Flintlock (and any appearanceMasks Soul) hides melee Main/Sub weapon models cleanly.
        if (flag != 0u && have_actor_id && engine().should_hide_weapon_slot(actor_id, slot, now_ms)) {
            if (slot == 7u)
                clear_weapon_meshes_for_actor(actor);
            engine().increment_hook_hit("attach_equip_model");
            if (g_orig_attach_equip_model != nullptr) {
                g_orig_attach_equip_model(actor, edx, nullptr, slot_and_model & 0xF000u, actor_gen, 0u);
            }
            return;
        }

        // Main weapon model swap changes holstered weapon stance/orientation; recalibrate cached X delta.
        if (slot == 6u) {
            invalidate_sub_offhand_holstered_cache_for_actor(actor);
        }
    }

    // Keep the original ranged attachment so the same model draws and fires.
    // Only the draw-time pose changes, after checking the current Soul and gear.
    const auto prev_owner = g_tls_bow_owner;
    void* const prev_actor = g_tls_weapon_attach_actor;
    g_tls_bow_owner = 0;
    g_tls_weapon_attach_actor = nullptr;
    if (engine().enabled() && actor && (slot == 7u || slot == 8u)) {
        std::uint32_t actor_id = 0;
        const bool have_actor_id = safe_read_actor_server_id(static_cast<const std::uint8_t*>(actor), actor_id);
        const auto now_ms = GetTickCount64();
        // Berserker Dual-2H Sub-slot offhand weapon bone (0x7A) attachment registration.
        if (slot == 7u) {
            clear_weapon_meshes_for_actor(actor);
            const std::uint16_t sub_model_id = static_cast<std::uint16_t>(slot_and_model & 0x0FFFu);
            if (flag != 0u && res_handle != nullptr && have_actor_id &&
                engine().authorizes_sub_main_namespace(actor_id, sub_model_id, now_ms)) {
                engine().increment_hook_hit("attach_equip_model");
                g_tls_weapon_attach_actor = actor;
            }
        } else {
            clear_weapon_meshes_for_actor(actor, true);
            if (flag && res_handle && have_actor_id && bow_carry::model(static_cast<std::uint16_t>(slot_and_model & 0xFFFu))) {
                g_tls_bow_owner = actor_id;
                g_tls_weapon_attach_actor = actor;
            }
        }
    }

    if (g_orig_attach_equip_model != nullptr) {
        g_orig_attach_equip_model(actor, edx, res_handle, slot_and_model, actor_gen, flag);
    }
    g_tls_bow_owner = prev_owner;
    g_tls_weapon_attach_actor = prev_actor;
}

void* __fastcall hook_model_part_add_mesh(void* model_part, void* edx, void* os2_res)
{
    void* mesh = (g_orig_model_part_add_mesh != nullptr)
        ? g_orig_model_part_add_mesh(model_part, edx, os2_res)
        : nullptr;
    if (g_tls_weapon_attach_actor != nullptr &&
        model_part != nullptr && mesh != nullptr) {
        register_weapon_mesh(g_tls_weapon_attach_actor, model_part, mesh);
        if (!g_tls_bow_owner)
            safe_mark_sub_weapon_bone_active(model_part);
        engine().increment_hook_hit("model_part_add_mesh");
    }
    return mesh;
}

void soul_pre_mesh_draw_swap_impl(void* model_part, void* mesh) noexcept
{
    g_tls_saved_main_weapon_bone.count = 0;
    if (!engine().enabled() || g_orig_lookup_bone_index == nullptr)
        return;
    void* actor = nullptr;
    std::uint32_t bow_owner = 0;
    if (!find_weapon_actor(model_part, mesh, actor, bow_owner))
        return;
    if (bow_owner) {
        std::uint32_t current_id = 0, status = 0;
        const auto* owner = static_cast<const std::uint8_t*>(actor);
        if (!safe_read_actor_server_id(owner, current_id) || current_id != bow_owner ||
            !safe_read_actor_status(owner, status) || status != 0 ||
            !engine().should_carry_bow(bow_owner, GetTickCount64()))
            return;
    }

    const std::uint32_t idx_sub = g_orig_lookup_bone_index(model_part, nullptr, kSk2TagSubWeaponBone) & 0xFFu;
    if (!bow_owner && (idx_sub == 0u || idx_sub >= 256u))
        return;

    const std::uint32_t idx_spine = g_orig_lookup_bone_index(model_part, nullptr, kSk2TagSpineBone) & 0xFFu;

    // Ensure b0, 0x7A, and 0x01 remain marked active for CXiModelPart::UpdateSkeleton even if no
    // vanilla sub-namespace OS2 mesh is attached to this model_part.
    std::uint8_t* active_bones = nullptr;
    std::memcpy(&active_bones, reinterpret_cast<const std::uint8_t*>(model_part) + 0x1Cu, sizeof(active_bones));
    if (active_bones != nullptr) {
        if ((active_bones[0] & 0x80u) == 0u)
            active_bones[0] = 0x80u;
        if (!bow_owner && (active_bones[idx_sub] & 0x80u) == 0u)
            active_bones[idx_sub] = 0x80u;
        if (idx_spine > 0u && idx_spine < 256u && (active_bones[idx_spine] & 0x80u) == 0u)
            active_bones[idx_spine] = 0x80u;
    }

    float* matrices = nullptr;
    std::memcpy(&matrices, reinterpret_cast<const std::uint8_t*>(model_part) + 0x14u, sizeof(matrices));
    if (matrices == nullptr)
        return;

    // Read the exact skeleton bone index(es) consumed by this mesh's OS2 resource (os2_res->boneTable).
    // 1H weapons reference 0x72, whereas 2H Great Axes can reference a different weapon bone in boneTable.
    std::uint32_t target_bones[kMaxSavedWeaponBones]{};
    std::size_t target_count = 0;
    std::uint16_t os2_num_bones = 0;
    std::uint16_t os2_flags = 0;
    if (g_res_mgr_slot != nullptr && g_orig_resolve_resource != nullptr) {
        void* os2_handle = nullptr;
        std::memcpy(&os2_handle, reinterpret_cast<const std::uint8_t*>(mesh) + 0x08u, sizeof(os2_handle));
        void* res_mgr = *g_res_mgr_slot;
        if (os2_handle != nullptr && res_mgr != nullptr) {
            const void* os2_res = g_orig_resolve_resource(res_mgr, nullptr, os2_handle);
            if (os2_res != nullptr) {
                std::uint16_t* bone_tbl = nullptr;
                std::memcpy(&os2_flags, reinterpret_cast<const std::uint8_t*>(os2_res) + 0x32u, sizeof(os2_flags));
                std::memcpy(&bone_tbl, reinterpret_cast<const std::uint8_t*>(os2_res) + 0x3Cu, sizeof(bone_tbl));
                std::memcpy(&os2_num_bones, reinterpret_cast<const std::uint8_t*>(os2_res) + 0x40u, sizeof(os2_num_bones));
                if (bone_tbl != nullptr && os2_num_bones > 0u) {
                    const std::size_t limit = os2_num_bones < kMaxSavedWeaponBones ? os2_num_bones : kMaxSavedWeaponBones;
                    for (std::size_t i = 0; i < limit; ++i) {
                        const std::uint32_t b = bone_tbl[i];
                        if (bow_owner && (b == 0u || b >= 255u || b == idx_spine))
                            return;
                        if (b == 0u || b >= 256u || (!bow_owner && b == idx_sub))
                            continue;
                        bool dup = false;
                        for (std::size_t j = 0; j < target_count; ++j) {
                            if (target_bones[j] == b) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup)
                            target_bones[target_count++] = b;
                    }
                }
            }
        }
    }

    if (bow_owner) {
        // Never guess a bone for an unsupported mesh. Restore the original
        // matrices immediately after this draw, before any other mesh uses them.
        float back[16]{};
        if (!idx_spine || idx_spine == 0xFFu || !target_count || os2_num_bones > kMaxSavedWeaponBones ||
            !bow_carry::pose(matrices + idx_spine * 16u, back))
            return;
        for (std::size_t i = 0; i < target_count; ++i) {
            auto& saved = g_tls_saved_main_weapon_bone.entries[i];
            saved.target = matrices + target_bones[i] * 16u;
            std::memcpy(saved.saved, saved.target, sizeof saved.saved);
        }
        for (std::size_t i = 0; i < target_count; ++i) {
            std::memcpy(g_tls_saved_main_weapon_bone.entries[i].target, back, sizeof back);
            ++g_tls_saved_main_weapon_bone.count;
        }
        engine().increment_hook_hit("model_mesh_draw");
        return;
    }

    if (target_count == 0u) {
        const std::uint32_t idx_main = g_orig_lookup_bone_index(model_part, nullptr, kSk2TagMainWeaponBone) & 0xFFu;
        if (idx_main == 0u || idx_main == idx_sub || idx_main >= 256u)
            return;
        target_bones[target_count++] = idx_main;
    }

    float* sub_mat = matrices + (static_cast<std::size_t>(idx_sub) * 16u);
    float* first_src_mat = matrices + (static_cast<std::size_t>(target_bones[0]) * 16u);

    std::uint32_t actor_status = 1u;
    const bool have_status = safe_read_actor_status(static_cast<const std::uint8_t*>(actor), actor_status);
    const bool is_engaged = !have_status || (actor_status == 1u);

    if (is_engaged) {
        note_sub_offhand_engaged(model_part, mesh);
    }

    if (!is_engaged && idx_spine > 0u && idx_spine < 256u) {
        const float* root_mat = matrices;
        const float* spine_mat = matrices + (static_cast<std::size_t>(idx_spine) * 16u);
        const float* basis_mat = root_mat;
        float rel_b0[3]{}, shaft_b0[3]{};
        bool have_pose = compute_weapon_pose_in_basis(first_src_mat, root_mat, spine_mat + 12u, rel_b0, shaft_b0);
        if (!have_pose) {
            basis_mat = spine_mat;
            have_pose = compute_weapon_pose_in_basis(first_src_mat, spine_mat, spine_mat + 12u, rel_b0, shaft_b0);
        }

        HolsteredCrossCache cache{};
        const bool have_cache_entry = load_sub_offhand_holstered_cache(model_part, mesh, cache);
        bool cache_dirty = false;
        if (have_cache_entry) {
            bool bones_match = (cache.bone_count == target_count);
            for (std::size_t i = 0; bones_match && i < target_count; ++i) {
                if (cache.bones[i] != target_bones[i])
                    bones_match = false;
            }
            if (!bones_match) {
                cache = {};
                cache.bone_count = target_count;
                for (std::size_t i = 0; i < target_count; ++i)
                    cache.bones[i] = target_bones[i];
                cache_dirty = true;
            }

            if (!cache.locked && have_pose) {
                const bool on_back = (rel_b0[2] > 0.03f && std::fabs(shaft_b0[1]) > 0.55f);
                if (on_back) {
                    float inst_x[kMaxSavedWeaponBones][16]{};
                    bool inst_ok = true;
                    for (std::size_t i = 0; i < target_count; ++i) {
                        const float* src_mat = matrices + (static_cast<std::size_t>(target_bones[i]) * 16u);
                        float inst_sub[16]{};
                        if (!compute_crossed_back_weapon_matrix(src_mat, basis_mat, spine_mat + 12u,
                                                                kHolsteredBackDepthSep, inst_sub) ||
                            !compute_local_rigid_delta(inst_sub, src_mat, inst_x[i])) {
                            inst_ok = false;
                            break;
                        }
                    }
                    if (inst_ok) {
                        if (!cache.has_x) {
                            for (std::size_t i = 0; i < target_count; ++i)
                                std::memcpy(cache.x_cross[i], inst_x[i], sizeof(inst_x[i]));
                            cache.has_x = true;
                            cache.settle_frames = 1u;
                        } else {
                            const float dr0 = rel_b0[0] - cache.last_rel_b0[0];
                            const float dr1 = rel_b0[1] - cache.last_rel_b0[1];
                            const float dr2 = rel_b0[2] - cache.last_rel_b0[2];
                            const float ds0 = shaft_b0[0] - cache.last_shaft_b0[0];
                            const float ds1 = shaft_b0[1] - cache.last_shaft_b0[1];
                            const float ds2 = shaft_b0[2] - cache.last_shaft_b0[2];
                            const float drel2 = dr0 * dr0 + dr1 * dr1 + dr2 * dr2;
                            const float dshaft2 = ds0 * ds0 + ds1 * ds1 + ds2 * ds2;
                            if (drel2 < (0.008f * 0.008f) && dshaft2 < (0.03f * 0.03f)) {
                                if (cache.settle_frames < 255u)
                                    ++cache.settle_frames;
                                if (cache.settle_frames >= 6u) {
                                    for (std::size_t i = 0; i < target_count; ++i)
                                        std::memcpy(cache.x_cross[i], inst_x[i], sizeof(inst_x[i]));
                                    cache.locked = true;
                                }
                            } else {
                                cache.settle_frames = 0u;
                            }
                        }
                        std::memcpy(cache.last_rel_b0, rel_b0, sizeof(rel_b0));
                        std::memcpy(cache.last_shaft_b0, shaft_b0, sizeof(shaft_b0));
                        cache_dirty = true;
                    }
                } else {
                    if (cache.settle_frames != 0u) {
                        cache.settle_frames = 0u;
                        cache_dirty = true;
                    }
                }
            }
            if (cache_dirty)
                store_sub_offhand_holstered_cache(model_part, mesh, cache);
        }

        float crossed_mats[kMaxSavedWeaponBones][16]{};
        bool all_ok = true;
        if (have_cache_entry && cache.has_x) {
            for (std::size_t i = 0; i < target_count; ++i) {
                const float* src_mat = matrices + (static_cast<std::size_t>(target_bones[i]) * 16u);
                if (!apply_local_rigid_delta(cache.x_cross[i], src_mat, crossed_mats[i])) {
                    all_ok = false;
                    break;
                }
            }
        } else {
            for (std::size_t i = 0; i < target_count; ++i) {
                const float* src_mat = matrices + (static_cast<std::size_t>(target_bones[i]) * 16u);
                if (!compute_crossed_back_weapon_matrix(src_mat, basis_mat, spine_mat + 12u,
                                                        kHolsteredBackDepthSep, crossed_mats[i])) {
                    all_ok = false;
                    break;
                }
            }
        }
        if (all_ok) {
            std::uint32_t logged = g_berserker_sub_holstered_log_count.load(std::memory_order_relaxed);
            if (logged < 2u) {
                const float dx = first_src_mat[12] - g_berserker_sub_holstered_last_t[0];
                const float dy = first_src_mat[13] - g_berserker_sub_holstered_last_t[1];
                const float dz = first_src_mat[14] - g_berserker_sub_holstered_last_t[2];
                if (logged == 0u || (dx * dx + dy * dy + dz * dz) > 0.0025f) {
                    const std::uint32_t next_log = logged + 1u;
                    if (g_berserker_sub_holstered_log_count.compare_exchange_strong(
                            logged, next_log, std::memory_order_acq_rel)) {
                        g_berserker_sub_holstered_last_t[0] = first_src_mat[12];
                        g_berserker_sub_holstered_last_t[1] = first_src_mat[13];
                        g_berserker_sub_holstered_last_t[2] = first_src_mat[14];
                        log::write(
                            L"Soulspire: Berserker sub-weapon holstered X #%u (status=%u locked=%u cached=%u mesh_bones=[%u,%u] spine=0x01=%u, "
                            L"src_t=(%.3f,%.3f,%.3f), out_t=(%.3f,%.3f,%.3f), spine_t=(%.3f,%.3f,%.3f))",
                            next_log, actor_status,
                            cache.locked ? 1u : 0u, cache.has_x ? 1u : 0u,
                            target_bones[0], target_count > 1u ? target_bones[1] : 0u,
                            idx_spine,
                            first_src_mat[12], first_src_mat[13], first_src_mat[14],
                            crossed_mats[0][12], crossed_mats[0][13], crossed_mats[0][14],
                            spine_mat[12], spine_mat[13], spine_mat[14]);
                    }
                }
            }
            for (std::size_t i = 0; i < target_count; ++i) {
                float* dst_mat = matrices + (static_cast<std::size_t>(target_bones[i]) * 16u);
                auto& slot = g_tls_saved_main_weapon_bone.entries[i];
                std::memcpy(slot.saved, dst_mat, sizeof(slot.saved));
                std::memcpy(dst_mat, crossed_mats[i], sizeof(slot.saved));
                slot.target = dst_mat;
            }
            g_tls_saved_main_weapon_bone.count = target_count;
            engine().increment_hook_hit("model_mesh_draw");
            return;
        }
    }

    std::uint32_t logged = g_berserker_sub_swap_log_count.load(std::memory_order_relaxed);
    if (logged < 2u) {
        const float dx = first_src_mat[12] - g_berserker_sub_swap_last_t[0];
        const float dy = first_src_mat[13] - g_berserker_sub_swap_last_t[1];
        const float dz = first_src_mat[14] - g_berserker_sub_swap_last_t[2];
        if (logged == 0u || (dx * dx + dy * dy + dz * dz) > 0.0025f) {
            const std::uint32_t next_log = logged + 1u;
            if (g_berserker_sub_swap_log_count.compare_exchange_strong(
                    logged, next_log, std::memory_order_acq_rel)) {
                g_berserker_sub_swap_last_t[0] = first_src_mat[12];
                g_berserker_sub_swap_last_t[1] = first_src_mat[13];
                g_berserker_sub_swap_last_t[2] = first_src_mat[14];
                const std::uint32_t idx_lhand = g_orig_lookup_bone_index(model_part, nullptr, kSk2TagLeftHandBone) & 0xFFu;
                float lhand_t[3]{};
                if (idx_lhand > 0u && idx_lhand < 256u) {
                    const float* lh = matrices + (static_cast<std::size_t>(idx_lhand) * 16u);
                    lhand_t[0] = lh[12];
                    lhand_t[1] = lh[13];
                    lhand_t[2] = lh[14];
                }
                const int distinct = (std::memcmp(first_src_mat, sub_mat, sizeof(g_tls_saved_main_weapon_bone.entries[0].saved)) != 0) ? 1 : 0;
                log::write(
                    L"Soulspire: Berserker sub-weapon swap #%u (status=%u mesh_bones=[%u,%u] num=%u flags=0x%04X <- 0x7A=%u, distinct=%d, "
                    L"src_t=(%.3f,%.3f,%.3f), sub7a_t=(%.3f,%.3f,%.3f), lhand7f_t=(%.3f,%.3f,%.3f))",
                    next_log, actor_status,
                    target_bones[0], target_count > 1u ? target_bones[1] : 0u,
                    static_cast<unsigned>(os2_num_bones), static_cast<unsigned>(os2_flags),
                    idx_sub, distinct,
                    first_src_mat[12], first_src_mat[13], first_src_mat[14],
                    sub_mat[12], sub_mat[13], sub_mat[14],
                    lhand_t[0], lhand_t[1], lhand_t[2]);
            }
        }
    }

    for (std::size_t i = 0; i < target_count; ++i) {
        float* dst_mat = matrices + (static_cast<std::size_t>(target_bones[i]) * 16u);
        auto& slot = g_tls_saved_main_weapon_bone.entries[i];
        std::memcpy(slot.saved, dst_mat, sizeof(slot.saved));
        std::memcpy(dst_mat, sub_mat, sizeof(slot.saved));
        slot.target = dst_mat;
    }
    g_tls_saved_main_weapon_bone.count = target_count;
    engine().increment_hook_hit("model_mesh_draw");
}

void __stdcall soul_pre_mesh_draw_swap(void* model_part, void* mesh) noexcept
{
    __try {
        soul_pre_mesh_draw_swap_impl(model_part, mesh);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // The post-draw hook restores any matrices already saved.
    }
}

void __stdcall soul_post_mesh_draw_restore() noexcept
{
    for (std::size_t i = 0; i < g_tls_saved_main_weapon_bone.count && i < kMaxSavedWeaponBones; ++i) {
        auto& slot = g_tls_saved_main_weapon_bone.entries[i];
        if (slot.target != nullptr) {
            std::memcpy(slot.target, slot.saved, sizeof(slot.saved));
            slot.target = nullptr;
        }
    }
    g_tls_saved_main_weapon_bone.count = 0;
}

__declspec(naked) void thunk_model_mesh_draw()
{
    __asm {
        push eax
        push ecx
        push edx
        mov edx, dword ptr [esp + 0x30]
        push ecx
        push edx
        call soul_pre_mesh_draw_swap
        pop edx
        pop ecx
        pop eax
        mov edx, dword ptr [esp + 0x24]
        push ebp
        push edx
        mov edx, dword ptr [esp + 0x34]
        push ebx
        push edx
        call dword ptr [eax + 0x1c]
        push eax
        push ecx
        push edx
        call soul_post_mesh_draw_restore
        pop edx
        pop ecx
        pop eax
        jmp dword ptr [g_model_mesh_draw_resume]
    }
}

// Finds a pattern starting strictly AFTER `after` inside FFXiMain.dll (for disambiguating twin sites).
std::uintptr_t scan_in_module(HMODULE mod, const char* pattern, std::uintptr_t after = 0)
{
    const auto base = reinterpret_cast<std::uintptr_t>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return 0;
    const std::uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
    const std::uintptr_t start = (after > base && after < end) ? after : base;
    return scan::find(start, static_cast<std::size_t>(end - start), pattern);
}

} // namespace

void clear_weapon_meshes() noexcept
{
    clear_all_sub_offhand_meshes();
}

void refresh_spell_menu() noexcept
{
    // The filter establishes the table on first use. Only revisit that
    // allocation while the validated global still points at it.
    if (!g_spell_res_table_base)
        return;
    if (!g_spell_lookup_table_slot || *g_spell_lookup_table_slot != g_spell_res_table_base) {
        g_spell_res_originals.clear();
        g_spell_res_table_base = nullptr;
        return;
    }
    sync_dynamic_spell_res_table(g_spell_res_table_base + 100u, 1);
}

void install_if_ready()
{
    if (g_attempted || !engine().enabled())
        return;

    const HMODULE ffxi = GetModuleHandleW(L"FFXiMain.dll");
    if (ffxi == nullptr)
        return;

    g_attempted = true;
    const auto base = reinterpret_cast<std::uintptr_t>(ffxi);

    retail::Adapter resolved{};
    const char* failed = nullptr;
    const auto* adapter = retail::select(ffxi, resolved, failed);
    if (!adapter) {
        log::write(L"Soulspire: retail adapter UNVERIFIED (%hs)", failed);
    } else {
        log::write(L"Soulspire: retail adapter %hs (offline validation)", adapter->id);
    }
    // Guard: refuse to double-patch if legacy external soulspire_native.dll is already loaded.
    if (!adapter || GetModuleHandleW(L"soulspire_native.dll") != nullptr) {
        if (adapter)
            log::write(L"Soulspire: legacy soulspire_native.dll is loaded; skipping VanaCore-native FFXiMain hook patching to prevent double-hooking (packet & Lua state bridge remain active)");
        std::vector<HookStatus> statuses;
        statuses.push_back({"packet_lifecycle", "packets", "vanacore_shared", "replaced", 0, true, 0, "vanacore::packets integrated"});
        unsigned shared = kCapVanaCoreNative | kCapNativeTextures | kCapNativeInputOwnership;
        retail::reconcile(statuses, shared);
        engine().set_hook_statuses(std::move(statuses), shared);
        log::write(L"Soulspire: retail hooks withheld (1/%u active)", static_cast<unsigned>(std::size(retail::required)));
        return;
    }

    std::vector<HookStatus> statuses;
    std::uint32_t caps = kCapVanaCoreNative | kCapNativeTextures | kCapNativeInputOwnership;
    g_ability_list_slot = reinterpret_cast<std::uint8_t**>(base + adapter->ability_list_slot);

    // 1. Coordinated VanaCore-owned packet pipeline (zero competing detours on 0xDD6C0/0xDF7C0).
    statuses.push_back({"packet_lifecycle", "packets", "vanacore_shared", "replaced", 0, true, 0, "coordinated via vanacore::packets::process"});

    auto install_call = [&](const char* id, const char* group, std::uintptr_t at, CallPatch& patch,
                            void* repl, std::uint32_t cap_bit, auto& orig_out) {
        HookStatus st{};
        st.id = id;
        st.group = group;
        st.owner = "soulspire";
        st.disposition = "migrated";
        if (at == 0) {
            st.detail = "signature not found";
            statuses.push_back(std::move(st));
            return false;
        }
        st.rva = static_cast<std::uint32_t>(at - base);
        if (!patch.install(at, repl)) {
            st.detail = "call site patch failed or already patched";
            statuses.push_back(std::move(st));
            return false;
        }
        using TargetT = std::remove_reference_t<decltype(orig_out)>;
        if constexpr (std::is_pointer_v<TargetT>) {
            orig_out = reinterpret_cast<TargetT>(patch.original_callee);
        } else {
            orig_out = static_cast<TargetT>(patch.original_callee);
        }
        st.installed = true;
        st.detail = "installed";
        caps |= cap_bit;
        statuses.push_back(std::move(st));
        return true;
    };

    // Disambiguate MagicRowName (higher RVA ~0x22E4F5) vs AbilityRowName (lower RVA ~0x226129).
    const std::uintptr_t row1 = scan_in_module(ffxi, kPatMagicRowName);
    const std::uintptr_t row2 = row1 != 0 ? scan_in_module(ffxi, kPatMagicRowName, row1 + 16) : 0;
    const std::uintptr_t ability_row_at = (row1 != 0 && row2 != 0) ? row1 : 0;
    const std::uintptr_t magic_row_at   = (row1 != 0 && row2 != 0) ? row2 : 0;

    install_call("magic_row_name",   "actions", magic_row_at, g_magic_row_patch,
                 reinterpret_cast<void*>(&thunk_magic_row_name), kCapMagicNames, g_orig_magic_name);
    install_call("magic_desc",       "actions", scan::find(ffxi, kPatMagicDesc), g_magic_desc_patch,
                 reinterpret_cast<void*>(&thunk_magic_desc), kCapMagicDescs, g_orig_magic_desc);
    install_call("magic_target",     "actions", scan::find(ffxi, kPatMagicTarget), g_magic_target_patch,
                 reinterpret_cast<void*>(&thunk_magic_target), kCapMagicTarget, g_orig_magic_target);
    install_call("magic_icon",       "actions", scan::find(ffxi, kPatMagicIcon), g_magic_icon_patch,
                 reinterpret_cast<void*>(&hook_magic_icon), kCapMagicIcons, g_orig_magic_icon);

    install_call("ability_row_name", "actions", ability_row_at, g_ability_row_patch,
                 reinterpret_cast<void*>(&thunk_ability_row_name), kCapAbilityNames, g_orig_ability_name);
    install_call("ability_desc",     "actions", scan::find(ffxi, kPatAbilityDesc), g_ability_desc_patch,
                 reinterpret_cast<void*>(&thunk_ability_desc), kCapAbilityDescs, g_orig_ability_desc);
    install_call("ability_target",   "actions", scan::find(ffxi, kPatAbilityTarget), g_ability_target_patch,
                 reinterpret_cast<void*>(&thunk_ability_target), kCapAbilityTarget, g_orig_ability_target);
    install_call("ability_icon",     "actions", scan::find(ffxi, kPatAbilityIcon), g_ability_icon_patch,
                 reinterpret_cast<void*>(&hook_ability_icon), kCapAbilityIcons, g_orig_ability_icon);

    // Visibility & Eligibility hooks
    const std::uintptr_t can_use_at = scan::find(ffxi, kPatCanUseSpell);
    {
        HookStatus st{};
        st.id = "can_use_spell";
        st.group = "visibility";
        st.owner = "soulspire";
        st.disposition = "migrated";
        if (can_use_at != 0) {
            st.rva = static_cast<std::uint32_t>(can_use_at - base);
            void* trampoline = nullptr;
            if (g_can_use_spell_patch.install(can_use_at, reinterpret_cast<void*>(&hook_magic_filter), 5, &trampoline)) {
                g_orig_can_use_spell = reinterpret_cast<CanShowSpellFn>(trampoline);
                st.installed = true;
                st.detail = "detour installed (5B)";
                caps |= kCapMagicVisibility;
            } else {
                st.detail = "detour install failed";
            }
        } else {
            st.detail = "signature not found";
        }
        statuses.push_back(std::move(st));
    }

    // Consolidated magic_list_filter (0x22DAB9 + 0x10 = 0x22DAC9: `81 FE 00 02 00 00 7C 64`).
    // `can_use_spell` (0x22CDE0) already detours the call at 0x22DAB9; patching 0x22DAC9 lets active
    // non-BLU dynamic spells on >=512 IDs skip the Blue Magic equipped-slot filter (zero new hooks).
    {
        HookStatus st{};
        st.id = "magic_list_filter";
        st.group = "visibility";
        st.owner = "soulspire";
        st.disposition = "migrated";
        const std::uintptr_t magic_filter_at = scan::find(ffxi, kPatMagicFilterCall);
        if (magic_filter_at != 0) {
            const std::uintptr_t blu_cmp_at = magic_filter_at + 0x10u; // 0x22DAC9: cmp esi, 0x200; jl +0x64
            st.rva = static_cast<std::uint32_t>(blu_cmp_at - base);
            g_magic_list_blu_check_resume = blu_cmp_at + 6u;             // 0x22DACF (original JL)
            g_magic_list_add_row_resume   = magic_filter_at + 0x18u + 0x64u; // 0x22DB35 (add row to Magic List)
            if (g_magic_list_blu_bypass_patch.install(blu_cmp_at, reinterpret_cast<void*>(&thunk_magic_list_blu_bypass))) {
                st.installed = true;
                st.detail = "consolidated BLU-range bypass jump installed (5B)";
                caps |= kCapMagicVisibility;
            } else {
                st.detail = "jump patch failed";
            }
        } else {
            st.detail = "signature not found";
        }
        statuses.push_back(std::move(st));
    }

    // Hook #20 (Phase B.2): Ability/WeaponSkill list filter & compaction.
    install_call("ability_list_filter", "visibility", scan::find(ffxi, kPatAbilityFilterCall),
                 g_ability_filter_call_patch, reinterpret_cast<void*>(&thunk_ability_list_filter),
                 kCapAbilityVisibility, g_orig_set_list_count);

    {
        HookStatus st{};
        st.id = "missing_spell_bit";
        st.group = "visibility";
        st.owner = "soulspire";
        st.disposition = "migrated";
        const std::uintptr_t lookup_at = scan::find(ffxi, kPatSpellNameLookup);
        if (lookup_at != 0) {
            st.rva = static_cast<std::uint32_t>(lookup_at - base);
            g_spell_lookup_table_slot = reinterpret_cast<std::uint8_t**>(
                scan::operand(lookup_at, kSpellLookupTableOperand));
            void* trampoline = nullptr;
            if (g_missing_spell_bit_patch.install(lookup_at, reinterpret_cast<void*>(&hook_spell_name_lookup),
                                                  5, &trampoline)) {
                g_orig_spell_name_lookup = reinterpret_cast<SpellNameLookupFn>(trampoline);
                st.installed = true;
                st.detail = "spell name lookup detour installed (5B)";
                caps |= kCapSpellEligibility;
            } else {
                st.detail = "detour install failed";
            }
        } else {
            st.detail = "signature not found";
        }
        statuses.push_back(std::move(st));
    }

    {
        HookStatus st{};
        st.id = "menu_spell_elig";
        st.group = "visibility";
        st.owner = "soulspire";
        st.disposition = "migrated";
        // The range gate follows retail action state, recast, job/level and MP checks.
        // Verify the original upper-range branch lands beside the expected success epilogue.
        const std::uintptr_t range_at = scan::find(ffxi, kPatMenuSpellRange);
        const std::uintptr_t success_at = range_at == 0 ? 0 :
            scan::find(range_at + 0x6Cu, 0x1Fu, kPatMenuSpellSuccess);
        const std::uintptr_t reject_at = range_at == 0 ? 0 :
            scan::find(range_at - 0x54u, 0x15u, kPatMenuSpellReject);
        if (success_at != 0 && reject_at != 0) {
            st.rva = static_cast<std::uint32_t>(range_at - base);
            g_menu_spell_range_resume = range_at + 6u;       // original JL
            g_menu_spell_success_resume = success_at + 0x19u; // return 0
            g_menu_spell_reject_resume = reject_at + 0x0Cu;   // return 2
            if (g_menu_spell_elig_patch.install(range_at, reinterpret_cast<void*>(&thunk_menu_spell_range))) {
                st.installed = true;
                st.detail = "menu spell range gate installed (5B)";
                caps |= kCapSpellEligibility;
            } else {
                st.detail = "jump patch failed";
            }
        } else {
            st.detail = "range or continuation signature not found";
        }
        statuses.push_back(std::move(st));
    }

    // Job Identity label hooks (item tooltips + full Soul name)
    // The tooltip call is preceded by reads of the retail parsed item's job
    // and level fields. Require that layout for both item-display callbacks.
    const auto tooltip = scan::find(ffxi, "8B 81 DC 14 00 00 8B 10 8B 81 D0 14 00 00 52 66 8B 08 51 57 8B CD E8 ?? ?? ?? ?? 8B 4D 1C");
    install_call("tooltip_equipment_jobs", "identity", tooltip ? tooltip + 22 : 0, g_tooltip_jobs_patch,
                 reinterpret_cast<void*>(&hook_tooltip_jobs), 0u, g_orig_tooltip_jobs);
    const auto compare = tooltip ? scan::find(ffxi, "E8 ?? ?? ?? ?? F6 D8 1B C0 5F 25 40 40 40 00 5E 05 40 40 40 80 5B C2 08 00") : 0;
    install_call("compare_equipment_eligibility", "weapons", compare, g_compare_equipment_patch,
                 reinterpret_cast<void*>(&hook_compare_equipment), 0u, g_orig_compare_equipment);
    install_call("item_job_label",  "identity", scan::find(ffxi, kPatItemJobLabel), g_item_job_patch,
                 reinterpret_cast<void*>(&hook_item_job_label), kCapEquipSoulName, g_orig_item_job);
    // The adapters use retail register and record layouts. Check the image
    // fingerprint and the original CALL target before enabling each site.
    {
        g_menu_text = reinterpret_cast<MenuTextFn>(base + adapter->menu_text);
        auto menu_call = [&](const char* id, unsigned site, unsigned target, auto replacement,
                             CallPatch& patch, auto& original, unsigned cap = 0u) {
            const auto* op = reinterpret_cast<const std::uint8_t*>(base + site);
            const bool valid = op[0] == 0xe8 && site + 5 + read_u32_le(op + 1) == target;
            return install_call(id, "identity", valid ? base + site : 0, patch,
                                reinterpret_cast<void*>(replacement), cap, original);
        };
        menu_call("inspect_main_job", adapter->inspect_main_job, adapter->inspect_main_job_target, inspect_full_job, g_inspect_patch, g_inspect_lookup);
        if (menu_call("search_decode", adapter->search_decode, adapter->search_decode_target, decode_player_search, g_search_decode_patch, g_search_decode))
            menu_call("search_request", adapter->search_request, adapter->search_request_target, encode_player_search, g_search_encode_patch, g_search_encode);
        menu_call("search_job_sprite", adapter->search_job_sprite, adapter->search_job_sprite_target, normal_search_sprite, g_normal_patch, g_normal_sprite, kCapSearchSoulLabels);
        menu_call("search_master_job_sprite", adapter->search_master_job_sprite, adapter->search_job_sprite_target, master_search_sprite, g_master_patch, g_master_sprite);
        if (menu_call("full_job_name_1", adapter->full_job_name_1, adapter->inspect_main_job_target, search_full_job, g_full_job1_patch, g_orig_full_job1))
            menu_call("full_job_name_2", adapter->full_job_name_2, adapter->inspect_main_job_target, search_full_job, g_full_job2_patch, g_orig_full_job2);
    }

    // Native Commands menu ("menu    menuwind") hooks #28-#31 (Status -> Soulspire -> Equipment).
    g_menu_manager_instance   = reinterpret_cast<void*>(base + adapter->menu_manager_instance);
    g_orig_ffxi_new           = reinterpret_cast<FfxiOpNewFn>(base + adapter->orig_ffxi_new);
    g_orig_ffxi_delete        = reinterpret_cast<FfxiOpDeleteFn>(base + adapter->orig_ffxi_delete);
    g_orig_play_confirm_sound = reinterpret_cast<FfxiPlayConfirmSoundFn>(base + adapter->orig_play_confirm_sound);
    g_orig_frame_update_box   = reinterpret_cast<FfxiFrameUpdateBoxFn>(base + adapter->orig_frame_update_box);
    g_orig_btn_ctor           = reinterpret_cast<FfxiBtnCtorFn>(base + adapter->orig_btn_ctor);
    g_orig_btn_init           = reinterpret_cast<FfxiBtnInitFn>(base + adapter->orig_btn_init);
    g_orig_btn_recalc_rect    = reinterpret_cast<FfxiBtnRecalcRectFn>(base + adapter->orig_btn_recalc_rect);
    g_orig_btn_update_sprite  = reinterpret_cast<FfxiBtnUpdateSpriteFn>(base + adapter->orig_btn_update_sprite);
    g_orig_btn_set_state      = reinterpret_cast<FfxiBtnSetStateFn>(base + adapter->orig_btn_set_state);
    g_orig_list_push_back     = reinterpret_cast<FfxiListPushBackFn>(base + adapter->orig_list_push_back);
    g_orig_close_menu         = reinterpret_cast<FfxiCloseMenuFn>(base + adapter->orig_close_menu);

    const bool mw_c = install_call("menuwind_restore_cached", "commands_menu", scan::find(ffxi, kPatMenuWindRestoreCached),
                                   g_menuwind_restore_cached_patch, reinterpret_cast<void*>(&thunk_menuwind_restore_cursor),
                                   0u, g_orig_restore_saved_cursor);
    std::uintptr_t orig_restore_fresh = 0;
    const bool mw_f = install_call("menuwind_restore_fresh", "commands_menu", scan::find(ffxi, kPatMenuWindRestoreFresh),
                                   g_menuwind_restore_fresh_patch, reinterpret_cast<void*>(&thunk_menuwind_restore_cursor),
                                   0u, orig_restore_fresh);
    if (g_orig_restore_saved_cursor == 0 && orig_restore_fresh != 0)
        g_orig_restore_saved_cursor = orig_restore_fresh;
    const bool mw_n = install_call("menuwind_next_button", "commands_menu", scan::find(ffxi, kPatMenuWindNextButton),
                                   g_menuwind_next_button_patch, reinterpret_cast<void*>(&thunk_menuwind_next_button),
                                   0u, g_orig_get_next_button);

    bool mw_k = false;
    const std::uintptr_t mw_key_at = scan::find(ffxi, kPatMenuWindKeyItem);
    {
        HookStatus st{};
        st.id = "menuwind_key_item";
        st.group = "commands_menu";
        st.owner = "soulspire";
        st.disposition = "migrated";
        if (mw_key_at != 0) {
            st.rva = static_cast<std::uint32_t>(mw_key_at - base);
            g_menuwind_key_item_resume = mw_key_at + 5;
            if (g_menuwind_key_item_patch.install(mw_key_at, reinterpret_cast<void*>(&thunk_menuwind_key_item))) {
                st.installed = true;
                st.detail = "prologue jump installed (5B)";
                mw_k = true;
            } else {
                st.detail = "jump patch failed";
            }
        } else {
            st.detail = "signature not found";
        }
        statuses.push_back(std::move(st));
    }
    if (mw_c && mw_f && mw_n && mw_k) {
        caps |= kCapCommandsMenuEntry;
    }

    // Phase D weapon equipment & 3D presentation hooks (#22, #25-#27, #32-#35).
    g_item_res_mgr_slot = reinterpret_cast<void**>(base + adapter->item_res_mgr_slot);
    const std::uintptr_t get_inv_at = scan::find(ffxi, kPatGetInventoryItem);
    const std::uintptr_t get_res_at = scan::find(ffxi, kPatGetItemResource);
    g_orig_get_inv_item = reinterpret_cast<GetInventoryItemFn>(get_inv_at);
    g_orig_get_item_res = reinterpret_cast<GetItemResourceFn>(get_res_at);
    g_orig_lookup_bone_index = nullptr;

    const bool w_can_equip = install_call("can_equip_in_slot", "weapons", scan::find(ffxi, kPatCanEquipInSlot),
                                          g_can_equip_in_slot_patch, reinterpret_cast<void*>(&hook_can_equip_in_slot),
                                          0u, g_orig_can_equip_in_slot);

    auto install_jump = [&](const char* id, const char* group, const char* pat, JumpPatch& patch,
                            void* repl, std::uintptr_t& out_at) {
        HookStatus st{};
        st.id = id;
        st.group = group;
        st.owner = "soulspire";
        st.disposition = "migrated";
        out_at = scan::find(ffxi, pat);
        if (out_at != 0) {
            st.rva = static_cast<std::uint32_t>(out_at - base);
            if (patch.install(out_at, repl)) {
                st.installed = true;
                st.detail = "prologue jump installed (5B)";
            } else {
                st.detail = "jump patch failed";
            }
        } else {
            st.detail = "signature not found";
        }
        const bool ok = st.installed;
        statuses.push_back(std::move(st));
        return ok;
    };

    std::uintptr_t sub_weap_at = scan::find(ffxi, kPatSubWeaponEquip);
    if (sub_weap_at != 0) {
        g_sub_weapon_deny_resume  = sub_weap_at + 5u;
        g_sub_weapon_allow_resume = sub_weap_at + 0x0Fu;
    }
    const bool w_sub_equip = install_jump("sub_weapon_equip", "weapons", kPatSubWeaponEquip, g_sub_weapon_equip_patch,
                                          reinterpret_cast<void*>(&thunk_sub_weapon_equip), sub_weap_at);

    std::uintptr_t sub_menu_at = scan::find(ffxi, kPatSubMenuFilter);
    const auto sort_at = scan::find(ffxi, kPatItemSort);
    if (sub_weap_at && sort_at && sub_menu_at > sort_at && sub_menu_at - sort_at < 0x300 && w_can_equip) {
        g_item_table_offset = scroll_menu::table_offset(reinterpret_cast<const std::uint8_t*>(sub_menu_at + 22));
        const auto caller = unique_call_to(sub_weap_at - 0x700, sub_weap_at, sort_at);
        install_call("equipment_scroll_list", "weapons", g_item_table_offset ? caller : 0,
                     g_equipment_sort_patch, reinterpret_cast<void*>(&hook_equipment_sort), 0u, g_orig_equipment_sort);
    }
    // Some builds check general equipment eligibility again just before
    // CanEquipItemInSlot. Reuse the list colour decision at that same call.
    if (w_can_equip && g_orig_compare_equipment) {
        const auto slot_call = reinterpret_cast<std::uintptr_t>(g_can_equip_in_slot_patch.site);
        const auto confirm = unique_call_to(slot_call - 0x20, slot_call,
                                             reinterpret_cast<std::uintptr_t>(g_orig_compare_equipment));
        if (confirm) {
            CompareEquipmentFn original = nullptr;
            install_call("confirm_equipment_eligibility", "weapons", confirm, g_confirm_equipment_patch,
                         reinterpret_cast<void*>(&hook_compare_equipment), 0u, original);
        }
    }
    if (sub_menu_at != 0) {
        g_sub_menu_allow_resume = sub_menu_at + 5u;
        g_sub_menu_skip_resume  = sub_menu_at + 0x64u;
    }
    const bool w_sub_menu = install_jump("sub_menu_filter", "weapons", kPatSubMenuFilter, g_sub_menu_filter_patch,
                                         reinterpret_cast<void*>(&thunk_sub_menu_filter), sub_menu_at);

    std::uintptr_t sub_2h_at = scan::find(ffxi, kPatSub2HMainEquip);
    if (sub_2h_at != 0) {
        g_sub_2h_main_deny_resume  = sub_2h_at + 5u;
        g_sub_2h_main_allow_resume = sub_2h_at + 0x32u;
    }
    const bool w_sub_2h = install_jump("sub_2h_main_equip", "weapons", kPatSub2HMainEquip, g_sub_2h_main_equip_patch,
                                       reinterpret_cast<void*>(&thunk_sub_2h_main_equip), sub_2h_at);

    if (w_sub_equip)
        caps |= kCapSubWeaponRules;
    if (get_inv_at && get_res_at && w_can_equip && w_sub_equip && w_sub_menu && w_sub_2h)
        caps |= kCapSub2HRules;

    std::uintptr_t pc_sub_at = scan::find(ffxi, kPatPcSubModelResolve);
    if (pc_sub_at != 0) {
        g_pc_sub_model_resume = pc_sub_at + 7u;
        g_pc_look_tables = reinterpret_cast<const flintlock::ModelGroups* const*>(scan::operand(pc_sub_at, 10));
        const auto first = flintlock::first_file + 1;
        g_flintlock_pair_assets = dats::rom_path(first) == L"ROM\\448\\1.DAT" &&
                                  GetFileAttributesW(dats::path(first).c_str()) != INVALID_FILE_ATTRIBUTES;
    }
    const bool w_pc_sub = install_jump("pc_sub_model_resolve", "weapons", kPatPcSubModelResolve, g_pc_sub_model_resolve_patch,
                                       reinterpret_cast<void*>(&thunk_pc_sub_model_resolve), pc_sub_at);
    if (w_pc_sub)
        caps |= kCapWeaponModelResolve;

    clear_all_sub_offhand_meshes();
    bool w_attach = false;
    const std::uintptr_t attach_at = scan::find(ffxi, kPatAttachEquipModel);
    {
        HookStatus st{};
        st.id = "attach_equip_model";
        st.group = "weapons";
        st.owner = "soulspire";
        st.disposition = "migrated";
        if (attach_at != 0) {
            st.rva = static_cast<std::uint32_t>(attach_at - base);
            void* trampoline = nullptr;
            if (g_attach_equip_model_patch.install(attach_at, reinterpret_cast<void*>(&hook_attach_equip_model),
                                                   5, &trampoline)) {
                g_orig_attach_equip_model = reinterpret_cast<AttachEquipModelFn>(trampoline);
                st.installed = true;
                st.detail = "detour installed (5B)";
                w_attach = true;
            } else {
                st.detail = "detour install failed";
            }
        } else {
            st.detail = "signature not found";
        }
        statuses.push_back(std::move(st));
    }

    const bool w_add_mesh = install_call("model_part_add_mesh", "weapons", scan::find(ffxi, kPatModelPartAddMesh),
                                         g_model_part_add_mesh_patch, reinterpret_cast<void*>(&hook_model_part_add_mesh),
                                         0u, g_orig_model_part_add_mesh);

    const std::uintptr_t mark_sub_pat_at = scan::find(ffxi, kPatModelPartMarkSubBone);
    LookupBoneIndexFn resolved_lookup_bone = nullptr;
    if (install_call("model_part_mark_sub_bone", "weapons",
                     mark_sub_pat_at != 0 ? (mark_sub_pat_at + 4u) : 0u,
                     g_model_part_mark_sub_bone_patch,
                     reinterpret_cast<void*>(&hook_model_part_mark_sub_bone),
                     0u, resolved_lookup_bone) && resolved_lookup_bone != nullptr) {
        g_orig_lookup_bone_index = resolved_lookup_bone;
    }

    const std::uintptr_t mesh_vfn28_at = scan::find(ffxi, kPatMeshVfn28);
    if (mesh_vfn28_at != 0) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(mesh_vfn28_at);
        g_res_mgr_slot = reinterpret_cast<void**>(static_cast<std::uintptr_t>(read_u32_le(p + 9u)));
        std::int32_t rel = 0;
        std::memcpy(&rel, p + 15u, sizeof(rel));
        g_orig_resolve_resource = reinterpret_cast<ResolveResourceFn>(
            mesh_vfn28_at + 19u + static_cast<std::intptr_t>(rel));
        log::write(L"Soulspire: resolved OS2 resource resolver via mesh_vfn28 +0x%X (res_mgr=+0x%X, resolve=+0x%X)",
                   static_cast<unsigned>(mesh_vfn28_at - base),
                   static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(g_res_mgr_slot) - base),
                   static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(g_orig_resolve_resource) - base));
    } else {
        log::write(L"Soulspire: mesh_vfn28 signature not found; falling back to 0x72 sub-weapon bone swap");
    }

    std::uintptr_t mesh_draw_at = scan::find(ffxi, kPatModelMeshDraw);
    if (mesh_draw_at != 0)
        g_model_mesh_draw_resume = mesh_draw_at + 15u;
    const bool w_mesh_draw = install_jump("model_mesh_draw", "weapons", kPatModelMeshDraw, g_model_mesh_draw_patch,
                                          reinterpret_cast<void*>(&thunk_model_mesh_draw), mesh_draw_at);

    if (g_orig_lookup_bone_index && mesh_vfn28_at && w_attach && w_add_mesh && w_mesh_draw)
        caps |= kCapWeaponOffhandBone;

    log::write(L"Soulspire: native Ranged scroll list %ls (table +0x%X), shared confirmation %ls",
               g_equipment_sort_patch.site ? L"installed" : L"unavailable", g_item_table_offset,
               g_confirm_equipment_patch.site ? L"installed" : L"stock");
    retail::reconcile(statuses, caps);
    std::uint32_t ok_count = 0;
    for (const auto& h : statuses) {
        if (h.installed)
            ++ok_count;
        log::write(L"Soulspire hook [%hs] (%hs, owner=%hs): %ls at +0x%X (%hs)",
                   h.id.c_str(), h.group.c_str(), h.owner.c_str(),
                   h.installed ? L"OK" : L"FAIL", h.rva, h.detail.c_str());
    }
    engine().set_hook_statuses(std::move(statuses), caps);
    log::write(L"Soulspire: VanaCore-native hooks ready (%u/%u active, caps=0x%X)",
               ok_count, static_cast<unsigned>(engine().diagnostics().hooks_total), caps);
}

void uninstall()
{
    g_magic_row_patch.uninstall();
    g_magic_desc_patch.uninstall();
    g_magic_target_patch.uninstall();
    g_magic_icon_patch.uninstall();
    g_ability_row_patch.uninstall();
    g_ability_desc_patch.uninstall();
    g_ability_target_patch.uninstall();
    g_ability_icon_patch.uninstall();
    g_magic_list_blu_bypass_patch.uninstall();
    g_ability_filter_call_patch.uninstall();
    g_menu_spell_elig_patch.uninstall();
    g_item_job_patch.uninstall();
    g_tooltip_jobs_patch.uninstall();
    g_equipment_sort_patch.uninstall();
    g_confirm_equipment_patch.uninstall();
    g_compare_equipment_patch.uninstall();
    g_search_encode_patch.uninstall();
    g_search_decode_patch.uninstall();
    g_inspect_patch.uninstall();
    g_master_patch.uninstall();
    g_normal_patch.uninstall();
    g_full_job1_patch.uninstall();
    g_full_job2_patch.uninstall();
    g_menuwind_restore_cached_patch.uninstall();
    g_menuwind_restore_fresh_patch.uninstall();
    g_menuwind_next_button_patch.uninstall();
    g_can_equip_in_slot_patch.uninstall();
    g_model_part_add_mesh_patch.uninstall();
    g_model_part_mark_sub_bone_patch.uninstall();
    g_can_use_spell_patch.uninstall();
    g_missing_spell_bit_patch.uninstall();
    g_menuwind_key_item_patch.uninstall();
    g_sub_weapon_equip_patch.uninstall();
    g_sub_menu_filter_patch.uninstall();
    g_sub_2h_main_equip_patch.uninstall();
    g_pc_sub_model_resolve_patch.uninstall();
    g_attach_equip_model_patch.uninstall();
    g_model_mesh_draw_patch.uninstall();
    g_res_mgr_slot = nullptr;
    g_orig_resolve_resource = nullptr;
    g_berserker_sub_swap_log_count.store(0u, std::memory_order_relaxed);
    g_berserker_sub_holstered_log_count.store(0u, std::memory_order_relaxed);
    if (g_spell_lookup_table_slot && *g_spell_lookup_table_slot == g_spell_res_table_base)
        restore_dynamic_spell_res_table();
    g_spell_res_originals.clear();
    g_spell_res_table_base = nullptr;
    g_spell_lookup_table_slot = nullptr;
    clear_all_sub_offhand_meshes();
}

} // namespace vanacore::soulspire::hooks
