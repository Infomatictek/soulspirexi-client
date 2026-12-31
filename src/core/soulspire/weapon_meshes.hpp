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

// Resolved SK2 tag 0x7A on the character being drawn, independent of
// the viewer's race and the weapon's OS2 bone table.
constexpr bool elvaan_axe_rig(std::uint32_t sub) noexcept
{
    return sub == 94u || sub == 48u; // Elvaan M / F
}

inline bool elvaan_axe_pivot(std::uint32_t sub, const float* waist, const float* chest,
                              const float* basis, const float* main, BackCrossPivot& pivot) noexcept
{
    if (!elvaan_axe_rig(sub) || !waist || !bow_carry::valid_anchor(chest) ||
        !bow_carry::valid_anchor(basis) || !bow_carry::valid_anchor(main))
        return false;

    const auto project = [](const float* v, const float* axis) {
        const float norm = std::sqrt(axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2]);
        return (v[0]*axis[0] + v[1]*axis[1] + v[2]*axis[2]) / norm;
    };
    float offset[3]{}, span[3]{};
    float span2 = 0.f;
    for (int i = 0; i < 3; ++i) {
        span[i] = chest[12+i] - waist[i];
        span2 += span[i] * span[i];
        pivot.center[i] = waist[i] + .5f * span[i];
        offset[i] = main[12+i] - pivot.center[i];
    }
    if (!(span2 < 2.25f && project(span, basis+4) < -.10f))
        return false;
    const float x = project(offset, basis), y = project(offset, basis+4);

    // Near 45 degrees the shaft and the crossbar can exchange which row
    // looks most vertical. Prefer the row through the grip and mid-back
    // when the grip is far enough off center to distinguish them.
    float best = -1.f, sx = 0.f, sy = 0.f;
    for (int i = 0; i < 3; ++i) {
        const float* row = main + i*4;
        const float len = project(row, row);
        const float u = project(row, basis) / len, v = project(row, basis+4) / len;
        if (std::fabs(v) < .55f)
            continue;
        float score = std::fabs(v);
        if (x*x + y*y > .0025f)
            score += .5f * std::fabs(x*u + y*v) / std::sqrt(x*x + y*y);
        if (score > best) {
            best = score;
            sx = v < 0.f ? -u : u;
            sy = std::fabs(v);
        }
    }
    if (best < 0.f)
        return false;

    // A shallow shaft needs extra clearance at the blade. Use the side
    // of the head, tapering through center so small changes in lean
    // cannot jump directly from one shoulder to the other.
    constexpr float opening = 52.f * 3.14159265f / 180.f;
    const float angle = 2.f * std::atan2(sx, sy);
    const float head_side = (.60f + y) * sx / sy - x;
    const float spread = std::clamp(head_side / .06f, -1.f, 1.f);
    // Blend back to exact mirroring for steep diagonals.
    const float blend = std::clamp((std::fabs(angle) - .55f) / (opening - .55f), 0.f, 1.f);
    pivot.radians = angle * blend + opening * spread * (1.f - blend);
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

    std::uint64_t stable_since = 0, last_sample = 0;

    bool update_bones(const std::uint32_t* current, std::size_t count) noexcept
    {
        if (count == bone_count && std::equal(current, current + count, bones))
            return false;
        *this = {};
        bone_count = count;
        std::copy_n(current, count, bones);
        return true;
    }

    void sample_standard(const float* rel_b0, const float* shaft_b0,
                         const float (&inst_x)[kMaxSavedWeaponBones][16]) noexcept
    {
        if (!has_x) {
            for (std::size_t i = 0; i < bone_count; ++i)
                std::memcpy(x_cross[i], inst_x[i], sizeof(inst_x[i]));
            has_x = true;
            settle_frames = 1u;
        } else {
            const float dr0 = rel_b0[0] - last_rel_b0[0];
            const float dr1 = rel_b0[1] - last_rel_b0[1];
            const float dr2 = rel_b0[2] - last_rel_b0[2];
            const float ds0 = shaft_b0[0] - last_shaft_b0[0];
            const float ds1 = shaft_b0[1] - last_shaft_b0[1];
            const float ds2 = shaft_b0[2] - last_shaft_b0[2];
            const float drel2 = dr0 * dr0 + dr1 * dr1 + dr2 * dr2;
            const float dshaft2 = ds0 * ds0 + ds1 * ds1 + ds2 * ds2;
            if (drel2 < (0.008f * 0.008f) && dshaft2 < (0.03f * 0.03f)) {
                if (settle_frames < 255u)
                    ++settle_frames;
                if (settle_frames >= 6u) {
                    for (std::size_t i = 0; i < bone_count; ++i)
                        std::memcpy(x_cross[i], inst_x[i], sizeof(inst_x[i]));
                    locked = true;
                }
            } else {
                settle_frames = 0u;
            }
        }
        std::memcpy(last_rel_b0, rel_b0, sizeof(last_rel_b0));
        std::memcpy(last_shaft_b0, shaft_b0, sizeof(last_shaft_b0));
    }

    // Compare against the start of a real time interval. A 30 Hz pose
    // can be drawn repeatedly, and a sequence of small movements can
    // travel a long way while the character is sheathing.
    void sample_elvaan(std::uint64_t now, const float* rel, const float* shaft,
                       const float (&delta)[kMaxSavedWeaponBones][16]) noexcept
    {
        const auto distance2 = [](const float* a, const float* b) {
            float d2 = 0.f;
            for (int j = 0; j < 3; ++j)
                d2 += (a[j]-b[j]) * (a[j]-b[j]);
            return d2;
        };
        bool steady = has_x && now - last_sample <= 150u &&
            distance2(rel, last_rel_b0) < .008f*.008f &&
            distance2(shaft, last_shaft_b0) < .03f*.03f;
        for (std::size_t i = 0; steady && i < bone_count; ++i) {
            for (int r = 0; r < 4; ++r) {
                const float tolerance = r == 3 ? .008f : .03f;
                if (distance2(delta[i]+4*r, x_cross[i]+4*r) >= tolerance*tolerance)
                    steady = false;
            }
        }
        last_sample = now;
        if (!steady) {
            stable_since = now;
            std::memcpy(last_rel_b0, rel, sizeof(last_rel_b0));
            std::memcpy(last_shaft_b0, shaft, sizeof(last_shaft_b0));
        }
        locked = steady && now - stable_since >= 250u;
        if (!steady || locked) {
            std::memcpy(x_cross, delta, bone_count * sizeof(delta[0]));
            has_x = true;
        }
    }

    bool use_delta(std::uint32_t sub) const noexcept
    {
        return has_x && (locked || !elvaan_axe_rig(sub));
    }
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

void note_sub_offhand_engaged(const void* model_part, const void* mesh, std::uint32_t sub) noexcept
{
    if (model_part == nullptr || mesh == nullptr)
        return;
    if (g_sub_offhand_mesh_count.load(std::memory_order_acquire) == 0u)
        return;
    std::lock_guard lock(g_sub_offhand_mesh_mutex);
    for (auto& e : g_sub_offhand_meshes) {
        if (e.model_part == model_part && e.mesh == mesh) {
            if (elvaan_axe_rig(sub) && !e.holstered_cache.locked && e.holstered_cache.has_x)
                e.holstered_cache = {};
            else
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
