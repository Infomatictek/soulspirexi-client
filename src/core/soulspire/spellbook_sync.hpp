#pragma once

#include "state.hpp"

#include <charconv>
#include <cstdint>
#include <string_view>
#include <vector>

namespace vanacore::soulspire::spellbook_sync {

inline void parse_action_ids(std::string_view rest, std::vector<std::uint16_t>& ids,
                      std::uint16_t minimum, std::uint16_t maximum)
{
    while (!rest.empty()) {
        const auto comma = rest.find(',');
        const auto token = rest.substr(0, comma);
        std::uint16_t id = 0;
        const auto end = token.data() + token.size();
        const auto result = std::from_chars(token.data(), end, id);
        if (result.ec == std::errc{} && result.ptr == end && id >= minimum && id <= maximum)
            ids.push_back(id);
        if (comma == std::string_view::npos)
            break;
        rest.remove_prefix(comma + 1);
    }
}

inline bool parse_thorn_ranges(std::string_view rest, std::vector<std::uint16_t>& ids)
{
    auto parse_id = [](std::string_view token, std::uint16_t& id) {
        if (token.size() != 3)
            return false;
        const auto end = token.data() + token.size();
        const auto result = std::from_chars(token.data(), end, id);
        return result.ec == std::errc{} && result.ptr == end && id >= 512 && id < kTrustSpellBaseId;
    };
    while (!rest.empty()) {
        const auto comma = rest.find(',');
        const auto run = rest.substr(0, comma);
        const auto dash = run.find('-');
        std::uint16_t first = 0, last = 0;
        if (!parse_id(run.substr(0, dash), first) ||
            (!ids.empty() && first <= ids.back()))
            return false;
        last = first;
        if (dash != std::string_view::npos && (!parse_id(run.substr(dash + 1), last) || last <= first))
            return false;
        for (auto id = first; id <= last; ++id)
            ids.push_back(id);
        if (comma == std::string_view::npos)
            break;
        rest.remove_prefix(comma + 1);
        if (rest.empty())
            return false;
    }
    return true;
}

} // namespace vanacore::soulspire::spellbook_sync
