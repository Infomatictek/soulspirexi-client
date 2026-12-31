#pragma once

#include <cstddef>
#include <cstdint>

namespace vanacore::soulspire::experience {

// The server marks the saved Soul's scale in 0x061 mastery padding. The
// effective level can be below 10 under Level Sync. Never infer it from level.
struct Balance {
    unsigned job{}, level{}, current{}, required{};

    void observe(std::uint16_t id, const std::uint8_t* data, std::size_t length)
    {
        if (id == 0x00A || id == 0x00B)
            *this = {};
        if (id != 0x061)
            return;
        *this = {};
        if (!data || length < 0x70 || data[0x67] != 50 || !data[12] || data[12] > 22 || !data[13] || data[13] >= 75)
            return;
        const unsigned now = data[16] | (data[17] << 8);
        const unsigned next = data[18] | (data[19] << 8);
        if (now < next)
            *this = {data[12], data[13], now * 50, next * 50};
    }

    bool matches(unsigned main_job, unsigned main_level, unsigned now, unsigned next) const
    {
        return required && job == main_job && level == main_level && current == now * 50 && required == next * 50;
    }
};

// Packet handling, game.player() and menu drawing all run on the game thread.
inline Balance balance;
} // namespace vanacore::soulspire::experience
