#include "packets.hpp"

#include "input_ownership.hpp"
#include "state.hpp"

#include <cstring>
#include <string_view>

namespace vanacore::soulspire::packets {
namespace {

std::uint16_t read_u16_le(const std::uint8_t* p) noexcept
{
    std::uint16_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

std::uint32_t read_u32_le(const std::uint8_t* p) noexcept
{
    std::uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

bool observe_inventory_equip_packet(EngineState& st, std::uint16_t id, const std::uint8_t* data, std::size_t length)
{
    if (id == 0x01E) {
        if (length >= 0x0Bu)
            st.observe_inventory_count(data[8], data[9], read_u32_le(data + 4), data[0x0A]);
        return true;
    }
    if (id == 0x01F) {
        if (length >= 0x0Du)
            st.observe_inventory_item(data[0x0A], data[0x0B], read_u16_le(data + 8), read_u32_le(data + 4), data[0x0C]);
        return true;
    }
    if (id == 0x020) {
        if (length >= 0x11u)
            st.observe_inventory_item(data[0x0E], data[0x0F], read_u16_le(data + 0x0C), read_u32_le(data + 4), data[0x10]);
        return true;
    }
    if (id == 0x04F) {
        if (length >= 8u)
            st.clear_equipment();
        return true;
    }
    if (id == 0x050) {
        if (length >= 0x07u)
            st.observe_equip_slot(data[5], data[6], data[4]);
        return true;
    }
    return false;
}

// Extracts the null-terminated message payload from an S2C 0x017 chat packet (offset 23, 0-based).
// Matches Lua `string.sub(buf, 24):match('^([^%z]*)')` (1-based index 24 == 0-based offset 23).
std::string_view extract_0x017_message(const std::uint8_t* data, std::size_t length) noexcept
{
    if (data == nullptr || length < 25)
        return {};
    const char* start = reinterpret_cast<const char*>(data + 23);
    const std::size_t max_len = length - 23;
    std::size_t len = 0;
    while (len < max_len && start[len] != '\0')
        ++len;
    return std::string_view(start, len);
}

bool is_internal_transport_prefix(std::string_view msg) noexcept
{
    return msg.starts_with("[SSHUD]|") ||
           msg.starts_with("[SSMOB]|") ||
           msg.starts_with("[SSTAL]|") ||
           msg.starts_with("[SSBST]|") ||
           msg.starts_with("[SSCMP]|") ||
           msg.starts_with("[SSDSB]|") ||
           // Temporary BRAND-001 Phase 2 dual-protocol fallback (remove after server cutover + rollback window)
           msg.starts_with("[OXHUD]|") ||
           msg.starts_with("[OXMOB]|") ||
           msg.starts_with("[OXTAL]|") ||
           msg.starts_with("[OXBST]|");
}

bool observe_zone_or_action(EngineState& st, std::uint16_t id, const std::uint8_t* data,
                            std::size_t length, std::uint64_t now_ms)
{
    // 0x00A (Zone-In) / 0x00B (Zone-Out): clear stale per-zone Soul & mob state and release UI capture.
    if (id == 0x00A || id == 0x00B) {
        // Production Soul replies carry job and branch. Zone-in supplies the local actor ID.
        const auto character_id = (id == 0x00A && length >= 8) ? read_u32_le(data + 4) : 0u;
        st.reset_session(character_id);
        input_ownership().release_all(id == 0x00A ? "zone_in" : "zone_out", now_ms);
        return true;
    }

    // Ranged attacks can also start while the actor is disengaged. Let
    // native animations own the bow from draw through release or interrupt.
    if (id == 0x028 && length >= 15) {
        const auto category = (data[10] >> 2) & 15;
        const auto arg = (read_u32_le(data + 10) >> 6) | (static_cast<std::uint32_t>(data[14]) << 26);
        if (category == 12 || category == 2 || category == 3) {
            const bool drawing = category == 12 && arg != 0x676C7073u; // RangedInterrupt
            // The back must wait for the entire release. A hidden bow can
            // rejoin the hand during follow-through. Visible draws always win.
            const auto back = drawing ? 12000u : 2000u;
            const auto hand = category == 2 ? 800u : (category == 12 && !drawing ? 200u : back);
            st.note_bow_action(read_u32_le(data + 5), now_ms + back, now_ms + hand);
        }
        return true;
    }

    return false;
}

} // namespace

void on_incoming(EngineState& st, std::uint16_t id, const std::uint8_t* data, std::size_t length, std::uint64_t now_ms)
{
    if (!st.enabled() || data == nullptr || length < 4)
        return;

    if (observe_zone_or_action(st, id, data, length, now_ms))
        return;

    if (observe_inventory_equip_packet(st, id, data, length))
        return;

    // 0x0C8 (Party Roster / GP_SERV_COMMAND_GROUP_TBL): reconcile active Echo identities against
    // the authoritative party roster so dismissed/left/reordered Echoes never leave stale icons.
    // Layout: header(4) + kind(1) + pad(3) + 18 * 12-byte GroupTbl entries (UniqueNo at +0x00).
    if (id == 0x0C8 && length >= 20 && st.has_active_echoes()) {
        std::uint32_t member_ids[18]{};
        std::size_t count = 0;
        for (std::size_t i = 0; i < 18; ++i) {
            const std::size_t off = 8u + i * 12u;
            if (off + 4u > length)
                break;
            const std::uint32_t uid = read_u32_le(data + off);
            if (uid != 0)
                member_ids[count++] = uid;
        }
        st.reconcile_party_roster(member_ids, count);
        return;
    }

    // 0x061 (Char Stats): main job (+0x0C) and main job level (+0x0D).
    if (id == 0x061 && length >= 0x0E) {
        const std::uint8_t main_job = data[0x0C];
        const std::uint8_t main_lvl = data[0x0D];
        if (main_job >= 1 && main_job <= 22 && main_lvl >= 1 && main_lvl <= 99) {
            st.update_live_job_level(main_job, main_lvl);
        }
        return;
    }

    // 0x1FF (CrystalSocket / Soulspire Identity packet: "CRYS" at +4..+7).
    if (id == 0x1FF && length >= 16 && std::memcmp(data + 4, "CRYS", 4) == 0) {
        st.note_packet_1ff();
        st.increment_hook_hit("packet_lifecycle");
        const std::uint8_t ver = data[8];
        if (ver == 1 && length >= 64 && data[13] == 24) {
            // Authoritative 64-byte GP_SERV_COMMAND_CRYSTAL_COLLECTION reply:
            // [8]=ver(1), [9]=result, [10..11]=requestId, [12]=job, [13]=entryCount(24), [14]=level,
            // [16 + job*2]=ownedMask, [16 + job*2 + 1]=activeBranch
            const std::uint8_t result = data[9];
            const std::uint8_t job = data[12];
            const std::uint8_t level = data[14];
            if (result == 0 && job >= 1 && job <= 22) {
                const std::uint8_t branch = data[16 + static_cast<std::size_t>(job) * 2u + 1u];
                if (branch <= 3) {
                    st.set_active_soul(0, job, branch, level, branch > 0, "packet_1ff", now_ms);
                }
            }
        } else if (ver == 1 && length == 16) {
            // Compact 16-byte CRYS identity frame (unit/synthetic harness): [10]=job, [11]=branch, [12..15]=char_id
            const std::uint8_t job = data[10];
            const std::uint8_t branch = data[11];
            const std::uint32_t char_id = read_u32_le(data + 12);
            if (job >= 1 && job <= 22 && branch <= 3) {
                st.set_active_soul(char_id, job, branch, 0, branch > 0, "packet_1ff", now_ms);
            }
        }
        return;
    }

    // 0x1FC (Soulspire HUD Identity SSHD / Mastery SSMA / SSSI peer identity; temporary OXHD/OXSI compat).
    if (id == 0x1FC && length >= 8) {
        st.note_packet_1fc();
        st.increment_hook_hit("packet_lifecycle");
        if (length >= 16 && (std::memcmp(data + 4, "SSHD", 4) == 0 || std::memcmp(data + 4, "OXHD", 4) == 0)) {
            // Authoritative binary SSHD frame (4-byte magic; OXHD temporary compat):
            // [8]=ver(1), [9]=unlocked(0/1), [10]=job_id, [11]=key_len, [12..13]=kv_len, [16..]=soul_key
            const std::uint8_t ver = data[8];
            const bool unlocked = data[9] == 1;
            const std::uint8_t job_id = data[10];
            const std::uint8_t key_len = data[11];
            if (ver == 1 && !unlocked)
                st.observe_ward_status({});
            if (ver == 1 && unlocked && job_id >= 1 && job_id <= 22 && key_len > 0 &&
                static_cast<std::size_t>(16u + key_len) <= length) {
                const std::string_view key(reinterpret_cast<const char*>(data + 16), key_len);
                std::uint8_t resolved_job = 0, resolved_branch = 0;
                if (st.soul_key_to_pair(key, resolved_job, resolved_branch) && resolved_job == job_id) {
                    st.set_active_soul(0, resolved_job, resolved_branch, 0, resolved_branch > 0, "packet_1fc", now_ms);
                    if ((resolved_job == 3 && resolved_branch == 1) || (resolved_job == 16 && resolved_branch == 3)) {
                        const std::size_t fields = 16u + key_len;
                        const std::size_t size = data[12] | (data[13] << 8);
                        if (size <= length - fields)
                            st.observe_ward_status({reinterpret_cast<const char*>(data + fields), size});
                        else
                            st.observe_ward_status({});
                    }
                }
            }
        } else if (std::memcmp(data + 4, "SSMA", 4) == 0) {
            st.observe_ssma_packet(data, length, now_ms);
        } else if (length >= 24 && length <= 160 &&
                   (std::memcmp(data + 4, "SSSI", 4) == 0 || std::memcmp(data + 4, "OXSI", 4) == 0)) {
            // Variable-length nearby-player announcement from soulspire_soul_action_peers.
            const auto actor = read_u32_le(data + 10);
            const auto job = data[18], branch = data[19], name_len = data[20], key_len = data[21];
            const std::size_t end = 22u + name_len + key_len;
            if (data[8] != 1 || !actor || actor != read_u32_le(data + 14) ||
                name_len == 0 || name_len > 24 || key_len > 64 || ((end + 3u) & ~std::size_t(3)) != length)
                return;
            for (auto i = end; i < length; ++i) if (data[i]) return;
            if ((data[9] == 1 && branch >= 1 && branch <= 3 && key_len >= 2) ||
                (data[9] == 0 && !branch && !key_len))
                st.upsert_peer_soul(actor, job, branch, 0, now_ms);
        } else if (length == 16 && (std::memcmp(data + 4, "SSSI", 4) == 0 || std::memcmp(data + 4, "OXSI", 4) == 0)) {
            // Peer SSSI frame (4-byte magic; OXSI temporary compat):
            // [4..7]="SSSI", [8]=version(1), [9]=job, [10]=branch, [11]=effective_level, [12..15]=actor_id
            const std::uint8_t ver = data[8];
            const std::uint8_t job = data[9];
            const std::uint8_t branch = data[10];
            const std::uint8_t eff_level = data[11];
            const std::uint32_t actor_id = read_u32_le(data + 12);
            if (ver == 1 && actor_id != 0 && job >= 1 && job <= 22 && branch >= 1 && branch <= 3) {
                st.upsert_peer_soul(actor_id, job, branch, eff_level, now_ms);
            }
        }
        return;
    }

    // 0x1FD (Soulforge SSTL; temporary OXTL compat).
    if (id == 0x1FD && length >= 8 && (std::memcmp(data + 4, "SSTL", 4) == 0 || std::memcmp(data + 4, "OXTL", 4) == 0)) {
        st.note_packet_1fd();
        st.increment_hook_hit("packet_lifecycle");
        return;
    }

    // 0x1FE (Mob Status SSKE; temporary OXKE compat).
    if (id == 0x1FE && length >= 8 && (std::memcmp(data + 4, "SSKE", 4) == 0 || std::memcmp(data + 4, "OXKE", 4) == 0)) {
        st.note_packet_1fe();
        st.increment_hook_hit("packet_lifecycle");
        return;
    }

    // 0x017 (Silent Soulspire transport frames inside chat packets; temporary [OX*] compat).
    if (id == 0x017 && length >= 25) {
        const std::string_view msg = extract_0x017_message(data, length);
        if (msg.starts_with("[SSHUD]|") || msg.starts_with("[OXHUD]|")) {
            st.observe_oxhud_frame(msg.substr(8), now_ms);
        } else if (msg.starts_with("[SSBST]|") || msg.starts_with("[OXBST]|")) {
            st.observe_oxbst_frame(msg.substr(8), now_ms);
        } else if (msg.starts_with("[SSMOB]|") || msg.starts_with("[OXMOB]|")) {
            st.observe_oxmob_frame(msg.substr(8), now_ms);
        } else if (msg.starts_with("[SSTAL]|") || msg.starts_with("[OXTAL]|")) {
            st.note_oxtal_frame();
        } else if (msg.starts_with("[SSCMP]|")) {
            st.observe_sscmp_frame(msg.substr(8));
        } else if (msg.starts_with("[SSDSB]|")) {
            st.observe_ssdsb_frame(msg.substr(8));
        }
    }
}

bool should_suppress_for_game(EngineState& st, std::uint16_t id, const std::uint8_t* data, std::size_t length)
{
    if (!st.enabled() || id != 0x017 || data == nullptr || length < 25)
        return false;
    const std::string_view msg = extract_0x017_message(data, length);
    if (is_internal_transport_prefix(msg)) {
        st.note_suppressed_chat_frame();
        return true;
    }
    return false;
}

} // namespace vanacore::soulspire::packets
