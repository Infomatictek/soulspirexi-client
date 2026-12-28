#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace vanacore::soulspire::levels {

constexpr int jobs = 22, per_page = 5, pages = (jobs + per_page - 1) / per_page;
struct Job {
    int equipped = 0;
    int level[3]{};
};

// Compatibility with the server's existing binary Soulforge envelope (patch 0033).
constexpr std::uint32_t talent_magic = 0x4C54584Fu;
inline std::array<std::uint8_t, 16> request(std::uint16_t sequence)
{
    std::array<std::uint8_t, 16> packet{0x1F, 0x09};
    std::memcpy(packet.data() + 4, &talent_magic, 4);
    packet[8] = 1;
    packet[9] = 11;
    std::memcpy(packet.data() + 10, &sequence, 2);
    return packet;
}

struct Panel {
    enum State { closed, loading, ready, unavailable, timeout };
    State state = closed;
    std::uint32_t owner = 0;
    std::uint16_t sequence = 0;
    int page = 0, attempts = 0;
    std::uint64_t send_after = 0, deadline = 0;
    std::array<Job, jobs> rows{};

    void close()
    {
        state = closed;
        owner = 0;
        rows = {};
    }

    // Status previews its highlighted row even when no key was pressed this
    // frame. Repeated draws must preserve the page, timeout and request nonce.
    void highlight(std::uint32_t player, int job)
    {
        if (owner != player)
            close();
        if (!player || state != closed)
            return;
        owner = player;
        page = job >= 1 && job <= jobs ? (job - 1) / per_page : 0;
        sequence = static_cast<std::uint16_t>(sequence % 65535 + 1);
        attempts = 0;
        state = loading;
    }

    // Only for our own row. Native Cancel has already closed Status at hand-over.
    bool input(int event, std::uint32_t player, int job)
    {
        if (event < 1 || event > 5) {
            if (event == 6 || event == 7 || event == 0x1C)
                close();
            return false;
        }
        if (owner != player)
            close();
        if (event <= 2 || (event == 5 && (state == closed || state == timeout))) {
            if (event == 5)
                close();
            highlight(player, job);
        } else if (state == ready) {
            page = (page + (event == 4 ? pages - 1 : 1)) % pages;
        }
        return true;
    }

    bool due(std::uint64_t now)
    {
        if (state != loading || now < send_after || (attempts && now < deadline))
            return false;
        if (attempts == 2) {
            state = timeout;
            return false;
        }
        // Respect the server's one-second limit even across rapid reopens.
        send_after = now + 1200;
        deadline = ++attempts == 1 ? send_after : now + 3000;
        return true;
    }

    bool receive(const std::uint8_t* data, std::size_t size)
    {
        constexpr std::string_view prefix = "SSLEVELS|";
        if (size < 12 + prefix.size() ||
            (std::memcmp(data + 4, &talent_magic, 4) && std::memcmp(data + 4, "SSTL", 4)) ||
            std::memcmp(data + 12, prefix.data(), prefix.size()))
            return false;
        const std::size_t n = data[10] | (data[11] << 8);
        if (state != loading || !attempts || data[8] != 1 || n > 236 || n < prefix.size() || n > size - 12)
            return true;
        std::string_view body(reinterpret_cast<const char*>(data + 12), n);
        body.remove_prefix(prefix.size());
        for (std::uint32_t expected : {owner, static_cast<std::uint32_t>(sequence)}) {
            const auto split = body.find('|');
            if (split == body.npos)
                return true;
            std::uint32_t value = 0;
            const auto result = std::from_chars(body.data(), body.data() + split, value);
            if (result.ec != std::errc{} || result.ptr != body.data() + split || value != expected)
                return true;
            body.remove_prefix(split + 1);
        }
        if (body == "unavailable") {
            state = unavailable;
            return true;
        }
        if (body.size() != jobs * 7 || body.find_first_not_of("0123456789") != body.npos)
            return true;
        std::array<Job, jobs> snapshot{};
        for (auto& row : snapshot) {
            row.equipped = body[0] - '0';
            if (row.equipped > 3)
                return true;
            for (int i = 0; i < 3; ++i) {
                const int level = (body[1 + 2 * i] - '0') * 10 + (body[2 + 2 * i] - '0');
                if (level > 75 || (level && level < 10) || (!level && row.equipped == i + 1))
                    return true;
                row.level[i] = level;
            }
            body.remove_prefix(7);
        }
        rows = snapshot;
        state = ready;
        return true;
    }
};

// Status detail windows in the English menu DAT. Equipment and several other
// menus share their origin, so screen coordinates alone cannot identify them.
inline bool status_detail(std::string_view name)
{
    return name == "menu    joblevel" || name == "menu    masterle" || name == "menu    profile " ||
           name == "menu    btlskill" || name == "menu    mgcskill" || name == "menu    trdskill";
}

bool prepare();
void bind(const void* layout, int item, const void* manager);
bool input(const void* window, int event, int item);
bool replaces_detail(const void* window, const char* layout);
void draw(void* window);
void on_frame();
bool incoming(std::uint16_t id, const std::uint8_t* data, std::size_t length);

} // namespace vanacore::soulspire::levels
