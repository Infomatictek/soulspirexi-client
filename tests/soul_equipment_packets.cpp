#include "../src/core/soulspire/equipment.hpp"
#include "../src/core/soulspire/packets.hpp"
#include "../src/core/soulspire/state.hpp"
#include <cassert>
#include <cstring>
#include <string>
#include <vector>

int main() {
    using namespace vanacore::soulspire;
    auto& state = engine();
    state.set_enabled(true);
    state.reset_session(42);
    assert(!state.active_soul().equipment_current());
    const std::string key = "eq1=" + std::string(equipment::version);
    auto send = [&](const std::string& kv, bool truncate = false) {
        std::vector<std::uint8_t> frame(16 + kv.size());
        std::memcpy(frame.data() + 4, "SSHD", 4);
        frame[8] = 1;
        frame[10] = 3;
        frame[12] = static_cast<std::uint8_t>(kv.size());
        std::memcpy(frame.data() + 16, kv.data(), kv.size());
        packets::on_incoming(state, 0x1FC, frame.data(), frame.size() - truncate, 1);
        return state.active_soul().equipment_current();
    };
    assert(send("staff=1;" + key + ";other=2"));
    assert(!send("staff=1"));
    assert(!send(key + "0"));
    assert(!send("other=" + key));
    assert(!send(key + ";" + key));
    assert(!send(key, true));
    assert(send(key));
    state.set_active_soul(43, 3, 2, 10, true, "fixture", 2);
    assert(!state.active_soul().equipment_current());
    assert(send(key));
    equipment::pending_toggle.store(17594);
    const std::uint8_t zone_out[4]{};
    packets::on_incoming(state, 0x00B, zone_out, sizeof(zone_out), 3);
    assert(!state.active_soul().equipment_current());
    assert(!equipment::consume_toggle(17594));
}
