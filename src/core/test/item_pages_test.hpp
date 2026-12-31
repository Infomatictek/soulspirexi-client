#pragma once

#include "../listtext.hpp"
#include "../soulspire/item_pages.hpp"
#include "../soulspire/ranged_slots.hpp"

#include <optional>

namespace item_pages_test_detail {

inline unsigned item_page_level(std::uint16_t id, std::string_view name)
{
    for (const auto& p : vanacore::soulspire::item_pages::lookup(id))
        if (name == p.soul)
            return p.level;
    return 0u;
}

inline std::optional<int> item_page_damage(
    std::uint16_t id, std::string_view soul, std::string_view slot)
{
    for (const auto& p : vanacore::soulspire::item_pages::lookup(id))
        if (soul == p.soul && slot == p.slot)
            return p.damage;
    return std::nullopt;
}

inline void check_item_pages_catalog()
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
        valid &= p.damage >= -32767 && p.damage <= 65535;
        const bool mastery_slot = string_view(p.slot) == "Main" &&
            (string_view(p.soul) == "Berserker" || string_view(p.soul) == "Wayfarer" ||
             string_view(p.soul) == "Conflux" || string_view(p.soul) == "Opportunist");
        if (!mastery_slot)
            valid &= p.damage == -1;
        const string_view body(p.text);
        valid &= std::count(body.begin(), body.end(), '\n') < 8;
        for (string_view rest = body; !rest.empty();) {
            const auto line = rest.substr(0, rest.find('\n'));
            valid &= line.size() <= 34 && !line.empty();
            rest.remove_prefix(std::min(rest.size(), line.size() + 1));
        }
    }
    for (unsigned i = 0; i < 65536; ++i) {
        const auto id = static_cast<std::uint16_t>(i);
        matches &= item_page_level(id, "Bladewheel") == ranged::bladewheel_chakram_level(id);
        matches &= item_page_level(id, "Intercessor") == ranged::intercessor_spear_level(
            ranged::kJobWhm, ranged::kBranchIntercessor, 99, id);
        matches &= !!item_page_level(id, "Phantom") == (ranged::is_phantom_bolt(id) || id == 17216);
        matches &= !!item_page_level(id, "Flintlock") == (flintlock::source_slot(id, 0) >= 0 || flintlock::source_slot(id, 2) >= 0);
        matches &= !!item_page_level(id, "Spellfletcher") == (ranged::is_rng_bow(id) || ranged::is_rng_arrow(id) ||
                                                              ranged::is_spellfletcher_scroll(id) || ranged::is_spellfletcher_focus(id));
    }
    ::check(sorted && valid, "Soul pages are sorted by item and fit the detail panel");
    ::check(matches, "All ranged gear, spear and scroll pages agree with native item rules across all IDs");
    const auto staff = lookup(17594);
    ::check(staff.size() == 2 && staff[0].soul == string_view("Penitent") && staff[0].level == 10 &&
            string_view(staff[0].text).starts_with("Power 14  Delay 390") && item_page_level(17594, "Sensei") == 10,
            "Gelong Staff offers both Soul previews starting with its Penitent profile");
    ::check(item_page_level(14168, "Wayfarer") == 70 && item_page_level(14168, "Oathbreaker") == 70 &&
            item_page_level(26190, "Oathbreaker") == 99 && item_page_level(10828, "Berserker") == 97 && lookup(18256).size() == 2,
            "Boots, rings, belts and companion ammo have previews");
    ::check(lookup(0).empty() && lookup(65535).empty() && lookup(16640).empty(),
            "Missing items and ordinary Bronze Axe have no extra pages");
}

inline unsigned check_item_pages_damage_and_requirements()
{
    using namespace vanacore::soulspire::item_pages;

    const auto bronze_sword = item_page_damage(16535, "Conflux", "Main");
    const auto bronze_gaxe = item_page_damage(16704, "Berserker", "Main");
    const auto bronze_knuckles = item_page_damage(16385, "Wayfarer", "Main");
    const auto bronze_dagger = item_page_damage(16448, "Opportunist", "Main");
    const auto br_waist = item_page_damage(10828, "Berserker", "Waist");
    const auto way_feet = item_page_damage(14168, "Wayfarer", "Feet");
    ::check(bronze_sword && *bronze_sword >= 0 && bronze_gaxe && *bronze_gaxe >= 0 &&
            bronze_knuckles && *bronze_knuckles >= 0 && bronze_dagger && *bronze_dagger >= 0 &&
            br_waist && *br_waist == -1 && way_feet && *way_feet == -1,
            "Mastery weapon pages carry nonnegative base DMG while non-weapon pages default to -1");
    unsigned lv = 99;
    std::uint32_t jobs = 0;
    ::check(!repurposed(17594, lv, jobs) && lv == 99 && jobs == 0 &&
            repurposed(18798, lv, jobs) && lv == 10 && jobs == (1u << 11) &&
            repurposed(18256, lv, jobs) && lv == 1 && jobs == (1u << 20),
            "Only repurposed grips and Orphic Egg need replacement base requirements");
    ::check(!separate_requirements(14168, lv, jobs) && !separate_requirements(17594, lv, jobs) &&
            separate_requirements(18246, lv, jobs) && separate_requirements(16833, lv, jobs) &&
            separate_requirements(18148, lv, jobs) && lv == 1 && jobs == (1u << 20),
            "Keep normal job formatting on shared gear and separate only variant-specific requirements");
    ::check(!item_page_level(16767, "Berserker") && !item_page_level(16201, "Berserker") &&
            !item_page_level(19132, "Berserker"),
            "No Berserker conversion on inaccessible one-handed weapons or shields");
    const auto lines = base_lines(17594, "DMG:14\nMP +4\n[Penitent Lv.10]\nPower 14");
    const std::array actual{lines, base_lines(17594, "DMG:14\n[Other]"),
                            base_lines(18799, "old description"), base_lines(18256, "old latent")};
    ::check(actual == std::array{2u, 20u, 0u, 0u},
            "Base details exclude only obsolete and inline conditional descriptions");
    return lines;
}

inline void check_item_pages_repacking(
    vanacore::soulspire::item_pages::View& v,
    vanacore::soulspire::item_pages::Rows& raw,
    unsigned lines)
{
    using namespace vanacore::soulspire::item_pages;

    raw.fill(empty);
    const std::uint8_t overflow[] = {1, 0, 10, 11, 12, 13, 14, 15, 16, 17, 18, arrow,
                                     1, 0, 19, 0x32, 0x33, 0x46};
    std::copy(std::begin(overflow), std::end(overflow), raw.begin());
    const auto wrapped = base_lines(17594, "DMG:14\nMP +4\n[Penitent Lv.10]\n1\n2\n3\n4\n5\n6", description_rows(raw.data()));
    auto repacked = base_rows(raw.data(), wrapped);
    ::check(wrapped == 3 && repacked[4] == 12 && repacked[5] == 0x32 && repacked[6] == 0x33 &&
            repacked[7] == 0x3c && repacked[12] == empty,
            "Keep wrapped base lines and return displaced requirements to page one without Extended tooltips");
    raw[18] = 0x1e;
    repacked = base_rows(raw.data(), wrapped);
    ::check(repacked[5] == 0x32 && repacked[12] == 1 && repacked[14] == 0x1e &&
            base_lines(17594, "Unmodified\nDescription", 10) == 20,
            "Displaced requirements move independently of native augment rows and unmodified translations stay intact");
    raw.fill(empty);
    const std::uint8_t first[] = {1, 0, 10, 11, 12, 13, 0x32, 0x46};
    std::copy(std::begin(first), std::end(first), raw.begin());
    raw[12] = 1; raw[13] = 0; raw[14] = 14; raw[15] = arrow;
    raw[24] = 1; raw[25] = 0; raw[26] = 0x1e; raw[27] = 0x27; raw[28] = 0x3e;
    auto rows = base_rows(raw.data(), lines);
    v.select({17594, 1, 3});
    v.prepare(rows.data(), false, 12);
    ::check(rows[3] == 11 && rows[4] == 0x32 && rows[5] == 0x46 && rows[6] == 0xff &&
            rows[12] == 1 && rows[14] == 0x1e && rows[15] == 0x27 && rows[16] == 0x48 &&
            rows[24] == 0xff && v.native_count == 2 && raw[4] == 12 && raw[28] == 0x3e,
            "Keep jobs, note arrows and augments while removing a now-empty overflow page");
    ::check(!v.flip(0) && v.cursor.page == 0 && v.flip(1) && v.cursor.page == 1 &&
            v.flip(1) && v.cursor.page == 2 && !v.flip(1) && v.cursor.page == 0,
            "Native overflow precedes Souls and native flip wraps back to base");
    rows.fill(0x1d);
    v.prepare(rows.data(), false, 12);
    ::check(v.native_count == 3 && rows[11] == 0x1d && rows[35] == 0x1d && !v.flip(1) && v.flip(2),
            "Even three full native pages preserve every stat");
    rows.fill(0xff);
    std::fill_n(rows.begin(), 16, 0x1e);
    v.prepare(rows.data(), true, 36);
    ::check(v.native_count == 1 && rows[15] == 0x1e && rows[16] == arrow,
            "Extended tooltips keep merged augments and append the page indicator");
}

inline void check_item_pages_visibility_and_turns(
    vanacore::soulspire::item_pages::View (&views)[2],
    vanacore::soulspire::item_pages::Rows& raw,
    const int& focus,
    const int& modal)
{
    using namespace vanacore::soulspire::item_pages;

    auto& v = views[0];
    auto& other = views[1];
    other.select({16640, 0, 6});
    v.cursor.show(&focus, 7);
    other.cursor.show(&focus, 7);
    v.cursor.frame();
    other.cursor.frame();
    auto turn = [&] { return turn_visible(views, &focus, 7, "inventor"); };
    ::check(!turn_visible(views, &focus, 7, "menuwind") && !turn_visible(views, &modal, 7, "equip") &&
            !turn_visible(views, &focus, 8, "inventor") && turn() && v.cursor.page == 1 && !other.cursor.page,
            "Only the focused visible list handles Menu, ordinary comparison stays on base");
    const bool preserved = !v.select({17594, 1, 3}) && v.cursor.page == 1;
    const bool advanced = turn() && v.cursor.page == 2;
    const bool wrapped = turn() && v.cursor.page == 0;
    ::check(preserved && advanced && wrapped, "Per-frame rebuild preserves the cursor until wrap");
    ::check(!turn_visible(views, &focus, 7, "mnstorag") && !turn_visible(views, &focus, 7, "itmstora") &&
            !turn_visible(views, &focus, 7, "playermo") && !turn_visible(views, &focus, 7, "shopbuy") &&
            !v.cursor.page, "Storage selectors, Action and confirmation menus retain Menu");
    ::check(turn_visible(views, &focus, 7, "inspect") && v.cursor.page == 1 &&
            turn_visible(views, &focus, 7, "auchisto") && v.cursor.page == 2 && turn(),
            "Check and Auction History can open short gear previews");
    other.prepare(raw.data(), false, 12);
    v.native_count = 2;
    ::check(turn() && v.cursor.native == 1 && other.cursor.native == 1 && !v.cursor.page &&
            turn() && v.cursor.native == 0 && other.cursor.native == 2 && !v.cursor.page &&
            turn() && v.cursor.page == 1 && !other.cursor.native &&
            turn() && v.cursor.page == 2 && turn() && !v.cursor.page && !v.cursor.native && !other.cursor.native,
            "Two versus three native pages show all overflow, then both Soul pages, then both bases");
}

inline void check_item_pages_comparison_resets(
    vanacore::soulspire::item_pages::View (&views)[2],
    vanacore::soulspire::item_pages::Rows& raw,
    const int& focus,
    const int& modal)
{
    using namespace vanacore::soulspire::item_pages;

    auto& v = views[0];
    auto& other = views[1];
    auto turn = [&] { return turn_visible(views, &focus, 7, "inventor"); };
    // The equipped pane keeps the same item across row and focus changes.
    // Exercise the native page byte, including the ordinary comparison item.
    const auto equipped = other.cursor.selection;
    const auto reset_comparison = [&](auto reset) {
        View pair[2] = {v, other};
        auto& pane = pair[1];
        char game_page = 0;
        if (!turn_visible(pair, &focus, 7, "equip"))
            return false;
        pane.sync_native(game_page);
        if (game_page != 1)
            return false;
        reset(pane);
        pane.sync_native(game_page);
        if (game_page != 0 || pane.cursor.selection != equipped || pane.cursor.paired)
            return false;
        game_page = 1; // a later, ordinary native flip belongs to the game
        pane.sync_native(game_page);
        return game_page == 1;
    };
    ::check(reset_comparison([&](View& pane) { pane.cursor.show(&focus, 8); }),
            "Changing the highlighted row restores the equipped pane's native page");
    ::check(reset_comparison([&](View& pane) { pane.cursor.show(&modal, 7); }),
            "Moving focus restores a paired native overflow page");
    ::check(reset_comparison([](View& pane) {
        pane.cursor.frame();
        pane.cursor.frame();
    }), "A hidden comparison resets the native page once on reopening");
    ::check(reset_comparison([&](View& pane) {
        auto shorter = raw;
        shorter[24] = empty;
        pane.prepare(shorter.data(), false, 12);
    }), "Shrinking three native pages to two returns to base even when the old page still fits");
    other.prepare(raw.data(), true, 36);
    v.select({18798, 1, 3});
    v.native_count = 2;
    v.cursor.show(&focus, 7);
    for (int cycle = 0; cycle < 2; ++cycle) {
        ::check(turn() && v.cursor.native == 1 && !other.cursor.native &&
                turn() && v.cursor.page == 1 && !other.cursor.native &&
                turn() && !v.cursor.page && !v.cursor.native && !other.cursor.native,
                "A one-page ordinary comparison never turns to a blank page on a multi-page preview");
    }
    v.select({17594, 1, 3});
    v.cursor.show(&focus, 7);
    other.select({18798, 0, 7});
    other.cursor.show(&focus, 7);
    ::check(turn() && v.cursor.page == 1 && other.cursor.page == 1 &&
            turn() && v.cursor.page == 2 && !other.cursor.page && turn() && !v.cursor.page && !other.cursor.page,
            "Comparisons share a cycle and hold the shorter preview on its base");
    ::check(turn() && v.select({17594, 2, 3}) && !v.cursor.page && !v.cursor.visible &&
            v.flip(0) && v.select({17594, 2, 4}) && !v.cursor.page,
            "Another copy in a different bag or inventory slot starts on base");
    v.cursor.show(&focus, 1);
    v.flip(0);
    v.cursor.show(&focus, 2);
    ::check(!v.cursor.page && v.flip(0), "Moving to another list row resets the Soul page");
    v.cursor.show(&modal, 2);
    ::check(!v.cursor.page && v.flip(0), "Changing focused windows resets the Soul page");
    v.cursor.frame();
    v.cursor.frame();
    ::check(!v.cursor.page && !v.cursor.visible, "Closing a detail window clears the preview");
}

inline void check_item_pages_layout_and_slots(const int& focus)
{
    using namespace vanacore::soulspire::item_pages;

    const Bounds screen{0, 0, 800, 600}, short_box{10, 400, 376, 456};
    const auto anchored = place(short_box, screen, 366, 192, true, {});
    ::check(anchored.bottom == short_box.bottom && anchored.top == 264, "Bottom-anchored details grow up");
    const auto beside = place(short_box, screen, 366, 192, false, anchored);
    const auto stacked = place(short_box, {0, 0, 640, 480}, 366, 192, false, anchored);
    ::check(!beside.overlaps(anchored) && !stacked.overlaps(anchored) && stacked.top >= 0 && beside.right <= 800,
            "Keep adjacent and stacked previews inside the available menu area");
    short clip[4] = {100, 80, 466, 240};
    vanacore::listtext::PanelScale{}.apply(clip);
    ::check(clip[0] == 100 && clip[1] == 80 && clip[2] == 466 && clip[3] == 240,
            "Unscaled previews and Soul Levels keep the original clipping bounds");
    vanacore::listtext::PanelScale{1.5f, 20, 40}.apply(clip);
    ::check(clip[0] == 140 && clip[1] == 100 && clip[2] == 689 && clip[3] == 340,
            "At 150 percent the True Font clip follows the frame about its HUD anchor");
    vanacore::listtext::PanelScale{0.5f, 140, 340}.apply(clip);
    ::check(clip[0] == 140 && clip[1] == 220 && clip[2] == 415 && clip[3] == 340,
            "A reduced preview retains its bottom anchor and rounds partial pixels");
    View slots[4]{};
    char keys[6]{};
    for (int i = 0; i < 4; ++i) {
        slots[i].details = keys + i;
        slots[i].cursor.show(&focus, 7);
    }
    slots[0].cursor.page = 1;
    slots[2] = {};
    ::check(acquire(slots, keys + 4) == &slots[2] && slots[0].cursor.page == 1,
            "A free slot is preferred over an open comparison");
    slots[2].cursor.show(&focus, 7);
    ::check(!acquire(slots, keys + 5) && acquire(slots, keys) == &slots[0],
            "If every view is active keep existing previews intact");
    Cursor cursor;
    bool wraps = true;
    for (unsigned i = 1; i <= 67; ++i)
        wraps &= cursor.advance(66, true) && cursor.page == i % 67;
    ::check(wraps, "Virtual pages are independent of the native three-page capacity");
}

} // namespace item_pages_test_detail

// Run against the same index as the native detail window on Windows and Linux.
inline void check_item_pages()
{
    using namespace item_pages_test_detail;
    using namespace vanacore::soulspire::item_pages;

    check_item_pages_catalog();
    const unsigned lines = check_item_pages_damage_and_requirements();
    Rows raw;
    View views[2]{};
    check_item_pages_repacking(views[0], raw, lines);
    const int focus = 1, modal = 2;
    check_item_pages_visibility_and_turns(views, raw, focus, modal);
    check_item_pages_comparison_resets(views, raw, focus, modal);
    check_item_pages_layout_and_slots(focus);
}
