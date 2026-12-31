#pragma once

#include <cstdint>
#include <string>

namespace vanacore::soulspire {

struct ActiveSoul {
    std::uint32_t character_id = 0;
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    std::uint8_t effective_level = 0;
    bool known = false;
    std::string source; // "packet_1ff", "packet_1fc", "lua_bridge", "none"
    std::uint64_t updated_ms = 0;
};

} // namespace vanacore::soulspire
