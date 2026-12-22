#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>

namespace vanacore::soulspire::bow_carry {

// Nonzero appearance IDs of the Ranger bows in ranged_slots.hpp. They are
// ranged models even when the bow occupies Main. Never use the scroll's ID.
inline bool model(std::uint16_t id) noexcept
{
    static constexpr std::uint16_t bows[] = {
        31,32,33,34,35,36,37,38,40,41,43,44,45,46,47,48,50,51,
        82,86,91,98,101,104,108,115,118,119,122,126,129,132,133,138,140,144
    };
    return std::binary_search(std::begin(bows), std::end(bows), id);
}

struct Attachment {
    std::uint32_t owner = 0;
    std::uint16_t appearance = 0;
};

struct Fit {
    std::uint32_t root;
    float scale, lift, clearance;
};
constexpr std::uint32_t kTarutaruGrip = 45;

// The string midpoint and projectile share a joint, but the projectile is
// a separate one-joint mesh. Only unhide a complete bow, in any table order.
// The ranged tag (0x68) is not the grip on these skeletons.
inline const Fit* fit(const std::uint32_t* bones, std::size_t count, std::uint16_t id) noexcept
{
    if (!bones || (count != 4 && count != 6) || !model(id))
        return nullptr;
    // The same weapon geometry is used across rigs. Fit the stowed span
    // to the body and keep the lower tip above the ground.
    static constexpr Fit fits[] = {
        {26,            1.f, .18f, .23f}, // Elvaan F
        {kTarutaruGrip,.39f, .20f, .19f},
        {72,            1.f, .18f, .34f}, // Elvaan M
        {78,           .88f, .17f, .23f}, // Hume F
        {89,           .95f, .18f, .24f}, // Hume M and Mithra
        {102,           1.f, .18f, .38f}, // Galka
    };
    for (const auto& f : fits) {
        const auto root = f.root;
        const bool extra_hume = root == 78 && id == 122;
        const bool extra_galka = root == 102 && (id == 86 || id == 104);
        if (count == 6 && !extra_hume && !extra_galka)
            continue;
        const auto has = [&](std::uint32_t bone) {
            return std::find(bones, bones + count, bone) != bones + count;
        };
        if (has(root) && has(root + 2) && has(root + 3) && has(root + 4) &&
            (count == 4 || (has(extra_hume ? 7u : 6u) && has(13))))
            return &f;
    }
    return nullptr;
}

// Rest depth at the string midpoint in grip space. The ends are attached
// to the two limb tips. Asymmetric bows need the depth interpolated at
// the nock, which is not necessarily halfway between the ends.
inline float string_depth(std::uint16_t id, std::uint32_t root) noexcept
{
    if (id >= 38 && id <= 50)
        return .295f;
    switch (id) {
    case 51: case 144: return .312f;
    case 86: case 104: return .284f;
    case 98: case 108: return .431f;
    case 119: return .149f;
    case 126: return .421f;
    case 129: return .341f;
    case 132: return .372f;
    // This variant weights the Tarutaru nock 5% to the lower limb.
    case 133: return root == kTarutaruGrip ? .211f : .238f;
    case 138: return .334f;
    case 140: return .330f;
    default: return .298f;
    }
}

// In bow space the span is Z and the string sits along negative Y. Lay
// both in the plane of the animated back. The spine pivot is at the waist.
inline bool pose(const float* spine, const Fit& f, float* out) noexcept
{
    // Viewed from behind: upper tip beside the left ear, lower tip
    // beyond the right hip. Spine X points to the wearer's left.
    constexpr float c = .93969262f, s = .34202014f; // 20 degrees from up
    for (unsigned row = 0; row < 3; ++row) {
        float norm = 0;
        for (unsigned j = 0; j < 3; ++j)
            norm += spine[row*4+j] * spine[row*4+j];
        if (!(norm > 1e-6f && norm < 100.f) || !std::isfinite(spine[12+row]))
            return false;
    }
    for (unsigned j = 0; j < 3; ++j) {
        out[j] = -f.scale * spine[8+j];
        out[4+j] = f.scale * (c * spine[j] + s * spine[4+j]);
        out[8+j] = f.scale * (s * spine[j] - c * spine[4+j]);
        out[12+j] = spine[12+j] + .13f * f.scale * spine[j] - f.lift * spine[4+j]
                    + f.clearance * spine[8+j];
    }
    out[3] = out[7] = out[11] = 0.f;
    out[15] = 1.f;
    return true;
}

// Build the resting joints from the grip, independent of the previous
// draw or release. The limb pivots are shared across the supported rigs.
inline void rest_joint(const float* back, std::uint32_t offset, float depth, float* out) noexcept
{
    std::copy_n(back, 16, out);
    if (!offset)
        return;
    const float y = offset == 2 ? -depth : -.045f;
    const float z = offset == 2 ? -.07f : offset == 3 ? .36f : -.50f;
    for (unsigned j = 0; j < 3; ++j)
        out[12+j] += y * back[4+j] + z * back[8+j];
}

} // namespace vanacore::soulspire::bow_carry
