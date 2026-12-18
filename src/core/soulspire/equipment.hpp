#pragma once
#include <atomic>
#include <cstdint>
#include <string_view>

namespace vanacore::soulspire::equipment {
struct Profile {
    unsigned job, branch, slot, id, level;
    const char* name;
    unsigned power, delay;
    std::string_view fit;
    unsigned heavy, rapid, divine, extra;
    std::string_view trait;
    unsigned value;
};
inline constexpr Profile profiles[] = {
#include "equipment_data.inc"
};

// Only copy the ID. No game pointers cross frames.
inline std::atomic<unsigned> inspected{0};
struct Selection {
    const Profile* row = nullptr;
    unsigned job = 0, branch = 0, character = 0;
    bool expanded = false;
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
