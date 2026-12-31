#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>

namespace vanacore::soulspire::item_pages {

// Only public display data. No player state, equipment eligibility or stat calculation.
struct Page {
    std::uint16_t item;
    const char* soul;
    unsigned level;
    const char* slot;
    const char* text;
};

#include "item_pages.inc"

// Binary search by ID on selection changes, with no allocations or DAT scans.
inline std::span<const Page> lookup(std::uint16_t item)
{
    const auto first = std::lower_bound(std::begin(authored), std::end(authored), item,
                                        [](const Page& p, std::uint16_t id) { return p.item < id; });
    auto last = first;
    while (last != std::end(authored) && last->item == item)
        ++last;
    return {first, last};
}

inline bool focus_grip(std::uint16_t id)
{
    return id >= 18798 && id <= 18800;
}

// Only these repurposed items have no ordinary retail stats on this server.
// Client job masks reserve bit zero, unlike the corresponding SQL masks.
inline bool repurposed(std::uint16_t item, unsigned& level, std::uint32_t& jobs)
{
    if (focus_grip(item)) {
        level = 10;
        jobs = 1u << 11; // RNG
    } else if (item == 18256) {
        level = 1;
        jobs = 1u << 20; // SCH, Orphic Egg
    } else {
        return false;
    }
    return true;
}

// Strip only the conditional lines in the Testing overlay. Real description lines,
// augments, jobs and signatures retain their original native row IDs.
inline unsigned base_lines(std::uint16_t id, std::string_view description)
{
    if (focus_grip(id) || id == 18256)
        return 0;
    const auto marker = description.find("\n[Penitent Lv.");
    if (marker == std::string_view::npos)
        return 20;
    const auto base = description.substr(0, marker);
    return 1 + static_cast<unsigned>(std::count(base.begin(), base.end(), '\n'));
}

using Rows = std::array<std::uint8_t, 36>;
inline constexpr unsigned capacity = 12;
inline constexpr std::uint8_t empty = 0xff, arrow = 0x50;

inline Rows base_rows(const std::uint8_t* source, unsigned lines)
{
    Rows result;
    result.fill(empty);
    unsigned dest = 0;
    for (unsigned start = 0; start < result.size(); start += capacity) {
        unsigned count = 0;
        bool content = false;
        for (unsigned i = 0; i < capacity && source[start + i] != empty; ++i) {
            auto row = source[start + i];
            if (row == arrow || (row >= 0x0a + lines && row <= 0x1d))
                continue;
            if (row >= 0x46 && row <= 0x48)
                row -= 10;
            if (row > 1)
                content = true;
            result[dest + count++] = row;
        }
        if (!start || content) {
            while (count < 3)
                result[dest + count++] = 0;
            dest += capacity;
        } else {
            std::fill_n(result.begin() + dest, count, empty);
        }
    }
    return result;
}

// The arrow shares a note row when possible. Never displace a stat or augment.
inline void indicate(std::uint8_t* rows, unsigned limit)
{
    unsigned n = 0;
    while (n < limit && rows[n] != empty)
        ++n;
    if (!n)
        return;
    for (auto i = n; i > 0; --i) {
        if (rows[i - 1] >= 0x3c && rows[i - 1] <= 0x3e) {
            rows[i - 1] += 10;
            return;
        }
    }
    if (n < limit)
        rows[n] = arrow;
    else if (n > 2 && !rows[n - 1])
        rows[n - 1] = arrow;
}

struct Selection {
    std::uint16_t item = 0;
    std::uint8_t bag = 0, index = 0;
    bool operator==(const Selection&) const = default;
};

// One cursor per item-details object, including both sides of a comparison.
// Zero delegates to the native detail window. Soul pages never index its 3x12 table.
struct Cursor {
    Selection selection{};
    std::size_t page = 0;
    bool seen = false, visible = false;
    const void* focus = nullptr;
    int row = -1;
    void select(Selection next)
    {
        if (!(selection == next))
            *this = Cursor{next};
    }
    void show(const void* window, int item)
    {
        if (focus != window || row != item)
            page = 0;
        seen = true;
        focus = window;
        row = item;
    }
    void frame()
    {
        if (!seen)
            *this = Cursor{selection};
        visible = seen;
        seen = false;
    }
    bool advance(std::size_t count, bool last_native)
    {
        if (!count || (!page && !last_native))
            return false;
        page = (page + 1) % (count + 1);
        return true;
    }
};

struct View {
    const char* details = nullptr; // identity only, never dereference between callbacks
    Cursor cursor;
    std::span<const Page> pages;
    unsigned lines = 20;
    unsigned native_count = 1;

    bool select(Selection next)
    {
        if (cursor.selection == next)
            return false;
        cursor.select(next);
        native_count = 1;
        pages = lookup(next.item);
        lines = base_lines(next.item, {});
        return true;
    }

    void prepare(std::uint8_t* rows, bool merged, unsigned limit)
    {
        native_count = 1;
        if (!merged)
            while (native_count < 3 && rows[native_count * capacity] != empty)
                ++native_count;
        if (!pages.empty())
            for (unsigned i = 0; i < native_count; ++i)
                indicate(rows + capacity * i, merged ? limit : capacity);
    }

    bool flip(unsigned native)
    {
        if (!cursor.advance(pages.size(), native + 1 >= native_count))
            return false;
        // On wrap the native multi-page base must itself turn back to page 1.
        return cursor.page || native_count == 1;
    }
};

inline bool turn_visible(std::span<View> views, const void* focused, int row, std::string_view layout)
{
    constexpr std::string_view lists[] = {"inventor", "equip", "bank", "itmstora", "mnstorag",
        "auclist", "shop", "playermo", "check", "trade", "delivery", "post1", "post2"};
    if (!focused || std::find(std::begin(lists), std::end(lists), layout) == std::end(lists))
        return false;
    const auto owns = [&](const View& v) {
        const auto& c = v.cursor;
        return (c.visible || c.seen) && c.focus == focused && c.row == row;
    };
    // For a comparison with overflow, let the game's paired Flip drive both.
    for (const auto& v : views)
        if (owns(v) && v.native_count > 1)
            return false;
    bool handled = false;
    for (auto& v : views)
        if (owns(v) && v.cursor.advance(v.pages.size(), true))
            handled = true;
    return handled;
}

} // namespace vanacore::soulspire::item_pages
