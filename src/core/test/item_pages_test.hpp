#pragma once

#include "../soulspire/item_pages.hpp"
#include "../soulspire/ranged_slots.hpp"

// Run against the same index as the native detail window on Windows and Linux.
inline void check_item_pages()
{
    using namespace vanacore::soulspire;
    using namespace item_pages;
    namespace ranged = ranged_slots;
    using std::string_view;
    bool sorted = true, valid = true, matches = true;
    unsigned previous = 0;
    for (const Page& p : authored) {
        sorted &= p.item >= previous;
        previous = p.item;
        valid &= p.level >= 1 && p.level <= 99 && *p.soul && *p.text && *p.slot;
        const string_view body(p.text);
        valid &= std::count(body.begin(), body.end(), '\n') < 8;
        for (string_view rest = body; !rest.empty();) {
            const auto line = rest.substr(0, rest.find('\n'));
            valid &= line.size() <= 34 && !line.empty();
            rest.remove_prefix(std::min(rest.size(), line.size() + 1));
        }
    }
    const auto level = [](std::uint16_t id, string_view name) {
        for (const Page& p : lookup(id))
            if (name == p.soul)
                return p.level;
        return 0u;
    };
    for (unsigned i = 0; i < 65536; ++i) {
        const auto id = static_cast<std::uint16_t>(i);
        matches &= level(id, "Bladewheel") == ranged::bladewheel_chakram_level(id);
        matches &= level(id, "Intercessor") == ranged::intercessor_spear_level(
            ranged::kJobWhm, ranged::kBranchIntercessor, 99, id);
        matches &= !!level(id, "Phantom") == (ranged::is_phantom_bolt(id) || id == 17216);
        matches &= !!level(id, "Flintlock") == (flintlock::source_slot(id, 0) >= 0 || flintlock::source_slot(id, 2) >= 0);
        matches &= !!level(id, "Spellfletcher") == (ranged::is_rng_bow(id) || ranged::is_rng_arrow(id) ||
                                                   ranged::is_spellfletcher_scroll(id) || ranged::is_spellfletcher_focus(id));
    }
    check(sorted && valid, "Soul pages are sorted by item and fit the detail panel");
    check(matches, "All ranged gear, spear and scroll pages agree with native item rules across all IDs");
    const auto staff = lookup(17594);
    check(staff.size() == 2 && staff[0].soul == string_view("Penitent") && staff[0].level == 10 &&
          string_view(staff[0].text).starts_with("Power 14  Delay 390") && level(17594, "Sensei") == 10,
          "Gelong Staff offers both Soul previews starting with its Penitent profile");
    check(level(14168, "Wayfarer") == 70 && level(14168, "Oathbreaker") == 70 &&
          level(26190, "Oathbreaker") == 99 && level(10828, "Berserker") == 97 && lookup(18256).size() == 2,
          "Boots, rings, belts and companion ammo have previews");
    check(lookup(0).empty() && lookup(65535).empty() && lookup(16535).empty(),
          "Missing items and ordinary Bronze Sword have no extra pages");
    unsigned lv = 99;
    std::uint32_t jobs = 0;
    check(!repurposed(17594, lv, jobs) && lv == 99 && jobs == 0 &&
          repurposed(18798, lv, jobs) && lv == 10 && jobs == (1u << 11) &&
          repurposed(18256, lv, jobs) && lv == 1 && jobs == (1u << 20),
          "Only repurposed grips and Orphic Egg need replacement base requirements");
    const auto lines = base_lines(17594, "DMG:14\nMP +4\n[Penitent Lv.10]\nPower 14");
    check(lines == 2 && base_lines(17594, "DMG:14\n[Other]") == 20 &&
          base_lines(18799, "old description") == 0 && base_lines(18256, "old latent") == 0,
          "Base details exclude only obsolete and inline conditional descriptions");

    Rows raw;
    raw.fill(item_pages::empty);
    const std::uint8_t first[] = {1, 0, 10, 11, 12, 13, 0x32, 0x46};
    std::copy(std::begin(first), std::end(first), raw.begin());
    raw[12] = 1; raw[13] = 0; raw[14] = 14; raw[15] = arrow;
    raw[24] = 1; raw[25] = 0; raw[26] = 0x1e; raw[27] = 0x27; raw[28] = 0x3e;
    auto rows = base_rows(raw.data(), lines);
    View views[2]{};
    auto& v = views[0];
    v.select({17594, 1, 3});
    v.prepare(rows.data(), false, 12);
    check(rows[3] == 11 && rows[4] == 0x32 && rows[5] == 0x46 && rows[6] == 0xff &&
          rows[12] == 1 && rows[14] == 0x1e && rows[15] == 0x27 && rows[16] == 0x48 &&
          rows[24] == 0xff && v.native_count == 2 && raw[4] == 12 && raw[28] == 0x3e,
          "Keep jobs, note arrows and augments while removing a now-empty overflow page");
    check(!v.flip(0) && v.cursor.page == 0 && v.flip(1) && v.cursor.page == 1 &&
          v.flip(1) && v.cursor.page == 2 && !v.flip(1) && v.cursor.page == 0,
          "Native overflow precedes Souls and native flip wraps back to base");
    rows.fill(0x1d);
    v.prepare(rows.data(), false, 12);
    check(v.native_count == 3 && rows[11] == 0x1d && rows[35] == 0x1d && !v.flip(1) && v.flip(2),
          "Even three full native pages preserve every stat");
    rows.fill(0xff);
    std::fill_n(rows.begin(), 16, 0x1e);
    v.prepare(rows.data(), true, 36);
    check(v.native_count == 1 && rows[15] == 0x1e && rows[16] == arrow,
          "Extended tooltips keep merged augments and append the page indicator");

    auto& other = views[1];
    other.select({16535, 0, 6});
    const int focus = 1, modal = 2;
    v.cursor.show(&focus, 7);
    other.cursor.show(&focus, 7);
    v.cursor.frame();
    other.cursor.frame();
    auto turn = [&] { return turn_visible(views, &focus, 7, "inventor"); };
    check(!turn_visible(views, &focus, 7, "menuwind") && !turn_visible(views, &modal, 7, "equip") &&
          !turn_visible(views, &focus, 8, "inventor") && turn() && v.cursor.page == 1 && !other.cursor.page,
          "Only the focused visible list handles Menu, ordinary comparison stays on base");
    check(!v.select({17594, 1, 3}) && v.cursor.page == 1 && turn() && v.cursor.page == 2 &&
          turn() && v.cursor.page == 0, "Per-frame rebuild preserves the cursor until wrap");
    other.prepare(raw.data(), false, 12);
    check(!turn() && !v.cursor.page, "Comparison with ordinary multi-page item delegates both native flips");
    other.prepare(raw.data(), true, 36);
    check(turn() && v.cursor.page == 1, "After merging, the comparison no longer defers to native overflow");
    other.select({18798, 0, 7});
    other.cursor.show(&focus, 7);
    check(turn() && v.cursor.page == 2 && other.cursor.page == 1 && turn() && !v.cursor.page && !other.cursor.page,
          "Two previews in comparison have independent page counts");
    check(turn() && v.select({17594, 2, 3}) && !v.cursor.page && !v.cursor.visible &&
          v.flip(0) && v.select({17594, 2, 4}) && !v.cursor.page,
          "Another copy in a different bag or inventory slot starts on base");
    v.cursor.show(&focus, 1);
    v.flip(0);
    v.cursor.show(&focus, 2);
    check(!v.cursor.page && v.flip(0), "Moving to another list row resets the Soul page");
    v.cursor.show(&modal, 2);
    check(!v.cursor.page && v.flip(0), "Changing focused windows resets the Soul page");
    v.cursor.frame();
    v.cursor.frame();
    check(!v.cursor.page && !v.cursor.visible, "Closing a detail window clears the preview");
    Cursor cursor;
    bool wraps = true;
    for (unsigned i = 1; i <= 67; ++i)
        wraps &= cursor.advance(66, true) && cursor.page == i % 67;
    check(wraps, "Virtual pages are independent of the native three-page capacity");
}
