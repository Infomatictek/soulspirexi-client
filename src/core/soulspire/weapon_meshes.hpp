#pragma once

#include "bow_carry.hpp"
#include "state.hpp"

#include <cstring>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace vanacore::soulspire::hooks {
namespace {

constexpr std::size_t kMaxSavedWeaponBones = 8u;
struct SavedBoneMatrixEntry {
    float* target = nullptr;
    float  saved[16]{};
};
struct SavedBoneMatrixState {
    std::size_t          count = 0;
    SavedBoneMatrixEntry entries[kMaxSavedWeaponBones]{};

    void restore() noexcept
    {
        for (std::size_t i = 0; i < count && i < kMaxSavedWeaponBones; ++i) {
            auto& slot = entries[i];
            if (slot.target != nullptr) {
                std::memcpy(slot.target, slot.saved, sizeof(slot.saved));
                slot.target = nullptr;
            }
        }
        count = 0;
    }
};
thread_local SavedBoneMatrixState g_tls_saved_main_weapon_bone{};

struct BowAnchor {
    std::uint32_t chest = 0, hand = 0;

    bool activate(std::uint8_t* active, std::uint32_t joint, bool ready) noexcept
    {
        if (ready && joint != bow_carry::kHumeFemaleBowHand)
            return false;
        if (active && joint > 0u && joint < 0xFFu)
            active[joint] |= 0x80u;
        chest = ready ? 0 : joint;
        hand = ready ? joint : 0;
        return true;
    }
};

bool prepare_bow_pose(float* matrices, std::uint32_t idx_spine, std::uint32_t idx_chest, std::uint16_t appearance,
                      const std::uint32_t* target_bones, std::size_t target_count,
                      std::uint16_t os2_num_bones, std::uint32_t bow_hand = 0) noexcept
{
    // Never guess a bone for an unsupported mesh. Restore the original
    // matrices immediately after this draw, before any other mesh uses them.
    if (!matrices || !idx_spine || idx_spine >= 0xFFu || target_count != os2_num_bones ||
        os2_num_bones > kMaxSavedWeaponBones || g_tls_saved_main_weapon_bone.count)
        return false;
    const auto* fit = bow_carry::fit(target_bones, target_count, appearance);
    if (!fit)
        return false;
    float back[16]{};
    if (bow_hand) {
        if (fit->root != bow_carry::kHumeFemaleGrip || bow_hand != bow_carry::kHumeFemaleBowHand ||
            bow_hand == idx_spine || !bow_carry::in_hand(matrices + bow_hand * 16u, back))
            return false;
    } else if (fit->root == bow_carry::kHumeFemaleGrip) {
        if (!idx_chest || idx_chest >= 0xFFu || idx_chest == idx_spine ||
            std::find(target_bones, target_bones + target_count, idx_chest) != target_bones + target_count)
            return false;
        if (!bow_carry::pose(matrices + idx_spine * 16u, matrices + idx_chest * 16u, *fit, back))
            return false;
    } else if (!bow_carry::pose(matrices + idx_spine * 16u, nullptr, *fit, back)) {
        return false;
    }
    const auto depth = bow_carry::string_depth(appearance, fit->root);
    // A few variants list extra body joints with negligible weights. Never
    // move those joints, even for the duration of this draw.
    constexpr std::uint32_t offsets[] = {0, 2, 3, 4};
    float carried[std::size(offsets)][16]{};
    for (std::size_t i = 0; i < std::size(offsets); ++i) {
        const auto joint = fit->root + offsets[i];
        if (joint == idx_spine)
            return false;
        auto& saved = g_tls_saved_main_weapon_bone.entries[i];
        saved.target = matrices + joint * 16u;
        std::memcpy(saved.saved, saved.target, sizeof saved.saved);
        bow_carry::rest_joint(back, offsets[i], depth, carried[i]);
    }
    for (std::size_t i = 0; i < std::size(offsets); ++i) {
        std::memcpy(g_tls_saved_main_weapon_bone.entries[i].target, carried[i], sizeof carried[i]);
        ++g_tls_saved_main_weapon_bone.count;
    }
    return true;
}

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
    bow_carry::Attachment bow{}; // No owner identifies the existing dual-wield attachment.
    HolsteredCrossCache holstered_cache{};
};
constexpr std::size_t kMaxSubOffhandMeshes = 64u;
std::mutex g_sub_offhand_mesh_mutex;
SubOffhandMeshEntry g_sub_offhand_meshes[kMaxSubOffhandMeshes]{};
std::atomic<std::uint32_t> g_sub_offhand_mesh_count{0};
thread_local bow_carry::Attachment g_tls_bow{};
thread_local void* g_tls_weapon_attach_actor = nullptr;

void clear_weapon_meshes_for_actor(const void* actor, bool bow = false) noexcept
{
    if (actor == nullptr)
        return;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    std::uint32_t count = 0;
    for (auto& e : g_sub_offhand_meshes) {
        if (e.actor == actor && (e.bow.owner != 0) == bow) {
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

void invalidate_sub_offhand_holstered_cache_for_actor(const void* actor) noexcept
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

void note_sub_offhand_engaged(const void* model_part, const void* mesh) noexcept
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

bool load_sub_offhand_holstered_cache(const void* model_part, const void* mesh, HolsteredCrossCache& out_cache) noexcept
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

void store_sub_offhand_holstered_cache(const void* model_part, const void* mesh, const HolsteredCrossCache& cache) noexcept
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

bool has_registered_sub_offhand_mesh_for_model_part(const void* model_part) noexcept
{
    if (model_part == nullptr)
        return false;
    if (g_sub_offhand_mesh_count.load(std::memory_order_acquire) == 0u)
        return false;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (const auto& e : g_sub_offhand_meshes) {
        if (!e.bow.owner && e.model_part == model_part && e.mesh != nullptr)
            return true;
    }
    return false;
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
            e.bow = g_tls_bow;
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
        free_slot->bow = g_tls_bow;
        free_slot->model_part = model_part;
        free_slot->mesh = mesh;
        ++count;
    }
    g_sub_offhand_mesh_count.store(count, std::memory_order_release);
}

bool find_weapon_actor(const void* model_part, const void* mesh, void*& out_actor, bow_carry::Attachment& bow) noexcept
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
            bow = e.bow;
            return true;
        }
    }
    return false;
}

} // namespace
} // namespace vanacore::soulspire::hooks
