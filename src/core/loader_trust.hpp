#pragma once

#include <string_view>

#include "../shared/vanacore/boot_info.hpp"

namespace vanacore::loader {

// Fail-closed TLS peer-key verification for lobby data link, lobby view relay, and PlayOnline profile relay.
// Both expected_key (from login auth) and presented_key (from TLS handshake) must be non-empty and identical.
inline bool verify_lobby_peer_key(const char* expected_key, std::string_view presented_key) noexcept
{
    if (expected_key == nullptr || expected_key[0] == '\0' || presented_key.empty())
        return false;
    return presented_key == std::string_view(expected_key);
}

// Fail-closed preflight check on GameLogin before opening TLS lobby or PlayOnline relay connections.
// Note: when lobby_tls != 0 or profile_relay != 0, a verified non-empty login SPKI key is mandatory.
inline bool lobby_security_ready(const GameLogin& login) noexcept
{
    if (login.lobby_tls == 0 && login.profile_relay == 0)
        return true;
    return login.server_key[0] != '\0';
}

} // namespace vanacore::loader
