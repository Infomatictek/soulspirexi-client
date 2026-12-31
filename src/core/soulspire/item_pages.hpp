#pragma once

#include "ranged_slots.hpp"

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
    int damage = -1;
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

inline bool separate_requirements(std::uint16_t id, unsigned& level, std::uint32_t& jobs)
{
    using namespace ranged_slots;
    // The same exceptions as adjust_tooltip_display. The job filter still
    // runs on the base mask, including for unrelated Souls on shared items.
    return repurposed(id, level, jobs) || bladewheel_chakram_level(id) ||
           is_phantom_bolt(id) || id == 17216 ||
           intercessor_spear_level(kJobWhm, kBranchIntercessor, 99, id);
}

// Strip only the conditional lines in the Testing overlay. Real description lines,
// augments, jobs and signatures retain their original native row IDs.
inline unsigned base_lines(std::uint16_t id, std::string_view description, unsigned displayed = 0)
{
    if (focus_grip(id) || id == 18256)
        return 0;
    const auto marker = description.find("\n[Penitent Lv.");
    if (marker == std::string_view::npos)
        return 20;
    const auto base = description.substr(0, marker);
    const unsigned minimum = 1 + static_cast<unsigned>(std::count(base.begin(), base.end(), '\n'));
    // The appended lines fit one row each. Extra wrapped rows belong to the
    // original description. Never discard them based only on newline count.
    const auto suffix = description.substr(marker);
    const auto added = static_cast<unsigned>(std::count(suffix.begin(), suffix.end(), '\n'));
    return displayed > added ? std::max(minimum, displayed - added) : minimum;
}

using Rows = std::array<std::uint8_t, 36>;
inline constexpr unsigned capacity = 12;
inline constexpr std::uint8_t empty = 0xff, arrow = 0x50;

inline unsigned description_rows(const std::uint8_t* rows)
{
    unsigned count = 0;
    for (unsigned start = 0; start < 36; start += capacity)
        for (unsigned i = start; i < start + capacity && rows[i] != empty; ++i)
            if (rows[i] >= 0x0a && rows[i] <= 0x1d)
                count = std::max(count, rows[i] - 0x0au + 1);
    return count;
}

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
        // The old suffix could have pushed the requirements onto a second
        // page. Bring them back with their notes when the base has room.
        if (start && content && lines < 20) {
            auto begin = result.begin() + dest;
            const auto end = begin + count;
            const auto jobs = std::find_if(begin, end, [](auto id) { return id >= 0x32 && id <= 0x34; });
            const auto first_free = std::find(result.begin(), result.begin() + capacity, empty);
            const auto metadata = [](auto id) {
                return (id >= 0x32 && id <= 0x34) || (id >= 0x3c && id <= 0x3e);
            };
            const bool has_description = std::any_of(begin, end, [](auto id) { return id >= 10 && id <= 0x1d; });
            if (jobs != end && !has_description &&
                std::count_if(begin, end, metadata) <= result.begin() + capacity - first_free) {
                std::copy_if(begin, end, first_free, metadata);
                auto tail = std::remove_if(begin, end, metadata);
                std::fill(tail, end, empty);
                count = static_cast<unsigned>(tail - begin);
                content = std::any_of(begin, tail, [](auto id) { return id > 1; });
            }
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
    std::size_t step = 0; // comparison-wide position, native pages followed by previews
    unsigned native = 0;
    bool paired = false;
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
            *this = Cursor{selection};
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

// Native menu coordinates, before HUD scaling. Keep an expanding comparison
// beside the other pane when possible, or stack the two on narrower screens.
struct Bounds {
    int left = 0, top = 0, right = 0, bottom = 0;

    bool overlaps(const Bounds& b) const
    {
        return b.right > b.left && b.bottom > b.top &&
               b.right > left && b.left < right && b.top < bottom && b.bottom > top;
    }
};

inline Bounds place(Bounds window, Bounds screen, int width, int height, bool upward, Bounds other)
{
    const int x = std::clamp(window.left, screen.left, screen.right - width);
    const int y = std::clamp(upward ? window.bottom - height : window.top, screen.top, screen.bottom - height);
    Bounds result{x, y, x + width, y + height};
    if (!result.overlaps(other))
        return result;
    const auto fits = [&](int l, int t) {
        return l >= screen.left && t >= screen.top && l + width <= screen.right && t + height <= screen.bottom;
    };
    if (fits(other.right + 2, y))
        return {other.right + 2, y, other.right + 2 + width, y + height};
    if (fits(other.left - width - 2, y))
        return {other.left - width - 2, y, other.left - 2, y + height};
    if (fits(x, other.bottom + 2))
        return {x, other.bottom + 2, x + width, other.bottom + 2 + height};
    if (fits(x, other.top - height - 2))
        return {x, other.top - height - 2, x + width, other.top - 2};
    return result;
}

struct View {
    const char* details = nullptr; // identity only, never dereference between callbacks
    Cursor cursor;
    Bounds bounds;
    std::span<const Page> pages;
    unsigned lines = 20;
    unsigned native_count = 1;
    // This survives a cursor reset until the live item callback can undo
    // the native overflow page we selected for a comparison.
    bool paired_overflow = false;

    void sync_native(char& native_page)
    {
        if (cursor.paired)
            native_page = static_cast<char>(cursor.native);
        else if (paired_overflow)
            native_page = 0;
        paired_overflow = cursor.paired && cursor.native != 0;
    }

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
        const auto previous = native_count;
        native_count = 1;
        if (!merged)
            while (native_count < 3 && rows[native_count * capacity] != empty)
                ++native_count;
        if (previous != native_count) {
            cursor.page = cursor.step = cursor.native = 0;
            cursor.paired = false;
        }
        if (!pages.empty())
            for (unsigned i = 0; i < native_count; ++i)
                indicate(rows + capacity * i, merged ? limit : capacity);
    }

    bool flip(unsigned native)
    {
        if (cursor.paired)
            return true; // both positions are already set by the one Menu event
        if (!cursor.advance(pages.size(), native + 1 >= native_count))
            return false;
        // On wrap the native multi-page base must itself turn back to page 1.
        return cursor.page || native_count == 1;
    }
};

// A closed comparison leaves a reusable slot. Prefer it to an active window,
// even when many ordinary items have been inspected since the last page turn.
inline View* acquire(std::span<View> views, const char* details)
{
    View* spare = nullptr;
    for (auto& v : views) {
        if (v.details == details)
            return &v;
        if (!v.details || (!spare && !v.cursor.seen && !v.cursor.visible))
            spare = &v;
    }
    if (spare) {
        *spare = {};
        spare->details = details;
    }
    return spare;
}

inline bool turn_visible(std::span<View> views, const void* focused, int row, std::string_view layout)
{
    constexpr std::string_view lists[] = {"inventor", "equip", "bank", "inspect", "auclist", "auchisto",
                                          "shop", "trade", "delivery", "post1", "post2"};
    if (!focused || std::find(std::begin(lists), std::end(lists), layout) == std::end(lists))
        return false;
    const auto owns = [&](const View& v) {
        const auto& c = v.cursor;
        return (c.visible || c.seen) && c.focus == focused && c.row == row;
    };
    unsigned panes = 0, native = 1;
    std::size_t previews = 0, step = 0;
    bool continuing = true;
    for (const auto& v : views) {
        if (!owns(v))
            continue;
        ++panes;
        native = std::max(native, v.native_count);
        previews = std::max(previews, v.pages.size());
        step = std::max(step, v.cursor.step);
        continuing = continuing && v.cursor.paired;
    }
    if (!previews || (panes == 1 && native > 1)) {
        for (auto& v : views)
            if (owns(v))
                v.cursor.paired = false;
        return false; // ordinary items and a lone native overflow keep their normal Flip
    }
    for (auto& v : views) {
        if (!owns(v))
            continue;
        auto& c = v.cursor;
        if (panes == 1) {
            c.paired = false;
            c.step = 0;
            return c.advance(v.pages.size(), true);
        }
        // Use one cycle for a comparison. A pane without a matching overflow
        // or Soul page shows its base, and both return to base together.
        c.paired = true;
        c.step = ((continuing ? step : 0) + 1) % (native + previews);
        c.native = c.step < v.native_count ? static_cast<unsigned>(c.step) : 0;
        c.page = c.step >= native && c.step < native + v.pages.size() ? c.step - native + 1 : 0;
    }
    return true;
}

} // namespace vanacore::soulspire::item_pages
