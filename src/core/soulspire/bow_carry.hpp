#pragma once

#include <algorithm>
#include <cmath>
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

// The character basis is right, down, back (row vectors). Keep the grip on
// the spine and rotate in its plane so the upper limb clears the shoulder.
// Preserve character scale and follow the animated spine during locomotion.
inline bool pose(const float* spine, float* out) noexcept
{
    constexpr float c = 0.819152f, s = 0.573576f; // 35 degrees
    for (unsigned row = 0; row < 3; ++row) {
        float norm = 0;
        for (unsigned j = 0; j < 3; ++j)
            norm += spine[row*4+j] * spine[row*4+j];
        if (!(norm > 1e-6f && norm < 100.f) || !std::isfinite(spine[12+row]))
            return false;
    }
    for (unsigned j = 0; j < 3; ++j) {
        out[j] = c * spine[j] + s * spine[4+j];
        out[4+j] = -s * spine[j] + c * spine[4+j];
        out[8+j] = spine[8+j];
        out[12+j] = spine[12+j] - 0.09f * spine[4+j] + 0.22f * spine[8+j];
    }
    out[3] = out[7] = out[11] = 0.f;
    out[15] = 1.f;
    return true;
}

} // namespace vanacore::soulspire::bow_carry
