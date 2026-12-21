#pragma once

#include "equipment_state.hpp"

#include <cstring>

namespace vanacore::soulspire::scroll_menu {

// KmItem::Sort (see itemlist.cpp) maintains three tables of 81 eight-byte
// entries. Row zero is reserved. The slot-mask test runs only for equipment.
// Read the table displacement from its following mov [edx + ebx*8 + disp],di.
// Refuse a build whose store instruction or table layout is unfamiliar.
inline unsigned table_offset(const std::uint8_t* store) noexcept
{
    if (store[0] != 0x66 || store[1] != 0x89 || store[2] != 0x7C || store[3] != 0xDA)
        return 0;
    const unsigned id = store[4];
    return id >= 0x20 && id <= 0x28 && id % 4 == 0 ? id - 4 : 0;
}

struct Row {
    std::uint32_t kind;
    std::uint16_t item;
    std::uint8_t slot;
    std::uint8_t extra;
};
static_assert(sizeof(Row) == 8);

// Keep the native list, cursor, confirmation and unequip paths. Copy whole
// rows only from this same bag's ordinary item tables. Match inventory index
// AND item against current server data, including a bound copy for removal.
inline unsigned include_scrolls(std::uint8_t* store, unsigned offset, const RangedEquipmentSnapshot& gear)
{
    if (!store || offset < 0x1C || offset > 0x24 || offset % 4 || !gear.active ||
        !ranged_slots::is_spellfletcher(gear.job, gear.branch, gear.effective_level) ||
        store[0x0C] != 2 || store[0x10] != 4)
        return 0;
    constexpr unsigned size = EquipmentTracker::kMaxSlots;
    auto* counts = store + 0x18;
    auto* rows = store + offset;
    auto& count = counts[2];
    if (!count || count > size)
        return 0;
    bool listed[size]{};
    for (unsigned i = 1; i < count; ++i) {
        Row row{};
        std::memcpy(&row, rows + (2 * size + i) * sizeof(Row), sizeof row);
        if (!row.slot || row.slot >= size || !ranged_slots::is_spellfletcher_scroll(row.item))
            return 0;
        listed[row.slot] = true;
    }
    const unsigned before = count;
    for (int key : {1, 0}) {
        if (counts[key] > size)
            continue;
        for (unsigned i = 1; i < counts[key] && count < size; ++i) {
            Row row{};
            std::memcpy(&row, rows + (key * size + i) * sizeof(Row), sizeof row);
            if (!row.slot || row.slot >= size || listed[row.slot] || !ranged_slots::is_spellfletcher_scroll(row.item))
                continue;
            for (const auto& page : gear.owned_scrolls) {
                if (page.bag != 0 || page.inv_slot != row.slot || page.item_id != row.item)
                    continue;
                std::memcpy(rows + (2 * size + count) * sizeof(Row), &row, sizeof row);
                listed[row.slot] = true;
                ++count;
                break;
            }
        }
    }
    return count - before;
}

} // namespace vanacore::soulspire::scroll_menu
