#pragma once
#include "../chat.hpp"
#include <atomic>
#include <cstdint>
#include <string_view>

namespace vanacore::soulspire::equipment {
struct Profile {
    unsigned job, branch, slot, id, level;
    const char* soul;
    const char* name;
    unsigned power, delay;
    std::string_view fit;
    unsigned heavy, rapid, divine, extra;
    std::string_view trait;
    unsigned value;
};
#include "equipment_data.inc"

// Checked only on a local HUD frame. Peer identity broadcasts never enable previews.
inline bool matches_hud(const std::uint8_t* data, std::size_t length) noexcept {
    if (!data || length < 16 || data[8] != 1 || data[10] < 1 || data[10] > 22)
        return false;
    const std::size_t offset = 16u + data[11];
    const std::size_t size = data[12] + 256u * data[13];
    if (offset + size > length)
        return false;
    std::string_view kv(reinterpret_cast<const char*>(data + offset), size);
    bool found = false;
    while (!kv.empty()) {
        const auto end = kv.find(';');
        const auto field = kv.substr(0, end);
        if (field.starts_with("eq1=")) {
            if (found || field.substr(4) != version)
                return false;
            found = true;
        }
        if (end == kv.npos)
            break;
        kv.remove_prefix(end + 1);
    }
    return found;
}

// Only copy the ID. No game pointers cross frames.
inline std::atomic<unsigned> inspected{0};
inline std::atomic<unsigned> visible{0};
inline std::atomic<unsigned> pending_toggle{0};

// Shared by the window message and DirectInput reads, in either order.
inline bool shortcut(bool panel, bool ctrl, bool alt, bool shift, bool typing) {
    if (!panel || !ctrl || alt || shift || typing)
        return false;
    bool open = false;
    std::string line;
    return !(chat::input_line(open, line) && open);
}

// Only a claimed, non-repeating key-down can request a toggle. Discard it
// when inspection changes before the next frame.
inline bool consume_toggle(unsigned item) noexcept {
    return pending_toggle.exchange(0) == item && item != 0;
}

struct Selection {
    const Profile* row = nullptr;
    unsigned job = 0, branch = 0, character = 0;
    bool expanded = false;

    bool active(unsigned level) const {
        return row && job == row->job && branch == row->branch && level >= 10 && level >= row->level;
    }

    void focus(unsigned id, unsigned j, unsigned b, unsigned c) {
        if (row && id == row->id && job == j && branch == b && character == c)
            return;
        row = nullptr;
        job = j;
        branch = b;
        character = c;
        expanded = false;
        if (!id)
            return;
        for (const auto& candidate : profiles) {
            if (candidate.id != id)
                continue;
            if (!row)
                row = &candidate; // inactive preview
            if (candidate.job == j && candidate.branch == b) {
                row = &candidate;
                expanded = true;
                break;
            }
        }
    }
    void toggle() { if (row) expanded = !expanded; }
};
} // namespace vanacore::soulspire::equipment
