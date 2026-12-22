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
};
thread_local SavedBoneMatrixState g_tls_saved_main_weapon_bone{};

bool prepare_bow_pose(float* matrices, std::uint32_t idx_spine, std::uint32_t root,
                      const std::uint32_t* target_bones, std::size_t target_count,
                      std::uint16_t os2_num_bones) noexcept
{
    // Never guess a bone for an unsupported mesh. Restore the original
    // matrices immediately after this draw, before any other mesh uses them.
    float back[16]{};
    if (!idx_spine || idx_spine == 0xFFu || !target_count || os2_num_bones > kMaxSavedWeaponBones ||
        !bow_carry::pose(matrices + idx_spine * 16u, back))
        return false;
    // The string and limbs use different bone tables. Move both relative
    // to the same ranged root, preserving the offsets between the joints.
    if (!root || root == 0xFFu || root == idx_spine)
        return false;
    float carried[kMaxSavedWeaponBones][16]{};
    for (std::size_t i = 0; i < target_count; ++i) {
        auto& saved = g_tls_saved_main_weapon_bone.entries[i];
        saved.target = matrices + target_bones[i] * 16u;
        std::memcpy(saved.saved, saved.target, sizeof saved.saved);
        float relative[16]{};
        if (!compute_local_rigid_delta(saved.saved, matrices + root * 16u, relative) ||
            !apply_local_rigid_delta(relative, back, carried[i]))
            return false;
    }
    for (std::size_t i = 0; i < target_count; ++i) {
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
    std::uint32_t       bow_owner = 0; // Zero identifies the existing dual-wield attachment.
    HolsteredCrossCache holstered_cache{};
};
constexpr std::size_t kMaxSubOffhandMeshes = 64u;
std::mutex g_sub_offhand_mesh_mutex;
SubOffhandMeshEntry g_sub_offhand_meshes[kMaxSubOffhandMeshes]{};
std::atomic<std::uint32_t> g_sub_offhand_mesh_count{0};
thread_local std::uint32_t g_tls_bow_owner = 0;
thread_local void* g_tls_weapon_attach_actor = nullptr;

void clear_weapon_meshes_for_actor(const void* actor, bool bow = false) noexcept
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
        if (!e.bow_owner && e.model_part == model_part && e.mesh != nullptr)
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

bool find_weapon_actor(const void* model_part, const void* mesh, void*& out_actor, std::uint32_t& bow_owner) noexcept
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

} // namespace
} // namespace vanacore::soulspire::hooks
