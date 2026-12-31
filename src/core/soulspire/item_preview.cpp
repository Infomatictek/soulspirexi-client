#include "item_preview.hpp"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../chat.hpp"
#include "../compat/ashita/host.hpp"
#include "../gameui.hpp"
#include "../hudwin.hpp"
#include "../itemlist.hpp"
#include "../itemtips.hpp"
#include "../listtext.hpp"
#include "../log.hpp"
#include "../menu_draw.hpp"
#include "../scan.hpp"
#include "../uispace.hpp"
#include "../../gfx/vanacore_gfx.h"
#include "item_pages.hpp"
#include "state.hpp"

namespace vanacore::soulspire::item_preview {
namespace {
using namespace item_pages;
menu_draw::FrameDraw frame = nullptr;
menu_draw::DrawString text = nullptr;
bool ready = false;

template<class T>
T field(const void* object, unsigned offset)
{
    T value;
    std::memcpy(&value, static_cast<const char*>(object) + offset, sizeof value);
    return value;
}

// Same CTkItemInfo fields as get_item_display in the compatibility layer.
// Slot zero is a shop, inspection or other item without an inventory address.
Selection selected(const char* details)
{
    if (!field<const void*>(details, 0x1c))
        return {};
    const auto index = field<std::uint8_t>(details, 0x26);
    return {field<std::uint16_t>(details, 0x24), index ? field<std::uint8_t>(details, 0x340) : std::uint8_t{}, index};
}

// One slot for each kept table in itemtips.cpp. Most screens have one, comparison has two.
View views[4];
View* find(const char* details)
{
    for (auto& v : views)
        if (v.details == details)
            return &v;
    return nullptr;
}

constexpr std::uint32_t white = 0x80808080, gold = 0x8080713c;
} // namespace

bool enabled()
{
    return engine().enabled() && (engine().capabilities() & kCapEquipSoulName);
}

void on_frame(bool hooks_ready)
{
    for (auto& v : views)
        v.cursor.frame();
    const bool hooks = enabled() && hooks_ready && chat::menu_draw_ready() && hudwin::manager();
    if (hooks && !ashita::resource_items_ready())
        itemlist::preload_names();
    if (!hooks || !ashita::resource_items_ready()) {
        if (ready)
            for (auto& v : views)
                v = {};
        ready = false;
        return;
    }
    static bool attempted = false;
    if (!attempted) {
        const auto game = GetModuleHandleW(L"FFXiMain.dll");
        if (!game || !uispace::find(game) || !gameui::enable_menu_input())
            return;
        attempted = true;
        frame = reinterpret_cast<menu_draw::FrameDraw>(scan::find(game, menu_draw::kFrameDraw));
        text = reinterpret_cast<menu_draw::DrawString>(scan::find(game, menu_draw::kDrawString));
        log::write(frame && text ? L"Soulspire: equipment preview pages ready" :
                                   L"Soulspire: equipment previews unavailable, preserving native details");
    }
    ready = frame && text;
}

bool base_jobs(std::uint16_t id, unsigned& level, std::uint32_t& jobs)
{
    return ready && item_pages::separate_requirements(id, level, jobs);
}

bool rebuild(const char* details, std::uint8_t* rows, char& native_page)
{
    if (!ready)
        return false;
    View* v = find(details);
    if (rows[0] != 1) {
        if (v && v->paired_overflow)
            native_page = 0;
        if (v)
            *v = {};
        return false;
    }
    if (!v)
        v = item_pages::acquire(views, details);
    if (!v)
        return false;
    const bool changed = v->select(selected(details));
    if (v->pages.empty())
        return false;
    if (changed)
        native_page = 0;
    if (changed && std::any_of(v->pages.begin(), v->pages.end(), [](const Page& p) {
            return std::string_view(p.soul) == "Penitent";
        })) {
        // The Testing overlay appends conditional lines to the English weapon DAT.
        const auto item = v->cursor.selection.item;
        const char* description = ashita::resource_display_description(item);
        v->lines = item_pages::base_lines(item, description ? description : "", item_pages::description_rows(rows));
    }
    const auto filtered = item_pages::base_rows(rows, v->lines);
    std::copy(filtered.begin(), filtered.end(), rows);
    return true;
}

void prepared(const char* details, std::uint8_t* rows, bool merged, unsigned limit, char& native_page)
{
    if (auto* v = ready ? find(details) : nullptr) {
        v->prepare(rows, merged, limit);
        // Apply the shared turn only inside the game's own per-item callback.
        // Never write to a cached comparison window between callbacks.
        v->sync_native(native_page);
    }
}

// Leave native overflow and augment turns alone until the last page. On wrap,
// the game's own Flip returns a multi-page base to its first page.
bool flip(const char* details)
{
    View* v = ready ? find(details) : nullptr;
    if (!v || v->cursor.selection != selected(details) || v->pages.empty())
        return false;
    return v->flip(field<std::uint8_t>(details, 0x380));
}

// Short items may not receive Flip. Take the mapped Menu action only for a
// visible preview owned by the exact focused list and cursor. A comparison
// uses one cycle for both panes, including their native pages.
bool menu(const void* focused, int row, std::string_view layout)
{
    return ready && item_pages::turn_visible(views, focused, row, layout);
}

static Panel inspect_live(const void* control)
{
    Panel panel;
    if (!ready || gameui::veiled(control))
        return panel;
    auto* details = field<char*>(control, 0x0c);
    auto* v = details ? find(details) : nullptr;
    if (!v)
        return panel;
    if (field<int>(control, 0x10) == 0xe || selected(details) != v->cursor.selection) {
        // Leave a pending reset for the next live rebuild. Never write to
        // the game object while its window is closing.
        v->cursor = {};
        v->pages = {};
        if (!v->paired_overflow)
            *v = {};
        return panel;
    }
    const auto* manager = hudwin::manager();
    const auto* focus = manager ? field<const char*>(manager, 0x54) : nullptr;
    v->cursor.show(focus, focus ? field<short>(focus, 0x4c) : -1);
    // Focus and row changes can arrive after the table was prepared. Reset
    // the equipped pane before its draw, even when its item did not change.
    if (!v->cursor.paired && v->paired_overflow)
        v->sync_native(details[0x380]);
    const int left = field<short>(control, 0x3a), top = field<short>(control, 0x3c);
    const int right = field<short>(control, 0x3e), bottom = field<short>(control, 0x40);
    v->bounds = {left, top, right, bottom};
    const auto current = v->cursor.page;
    if (!current || current > v->pages.size())
        return panel;
    const auto& page = v->pages[current - 1];
    int l, t, r, b;
    if (!uispace::area(l, t, r, b))
        return panel;
    if (const auto mastery_extra = engine().format_mastery_item_preview(page, v->cursor.selection, GetTickCount64());
        !mastery_extra.empty()) {
        std::snprintf(panel.extra, sizeof(panel.extra), "%s", mastery_extra.c_str());
    }
    int lines = 1 + static_cast<int>(std::count(page.text, page.text + std::strlen(page.text), '\n'));
    if (panel.extra[0] != '\0') {
        lines += 1 + static_cast<int>(std::count(panel.extra, panel.extra + std::strlen(panel.extra), '\n'));
    }
    const int needed_height = 64 + 16 * lines;
    double scale = 1, ox = 0, oy = 0;
    // At extreme HUD scales a whole preview may no longer fit. In that
    // case fall back to the normal menu scale instead of hiding the page.
    if (hudwin::scaled(control, scale, ox, oy) && scale > 0 &&
        r - l >= 366 * scale && b - t >= std::max(192, needed_height) * scale) {
        panel.control = control;
        l = static_cast<int>(ox + (l - ox) / scale);
        r = static_cast<int>(ox + (r - ox) / scale);
        t = static_cast<int>(oy + (t - oy) / scale);
        b = static_cast<int>(oy + (b - oy) / scale);
    }
    panel.width = std::min(366, r - l);
    panel.height = needed_height;
    if (panel.width < 300 || panel.height > b - t || bottom <= top || right <= left)
        return {};
    const auto* layout = field<const char*>(control, 4);
    const bool upward = layout && !std::memcmp(layout + 0x46, "menu    itemx", 13);
    item_pages::Bounds other{};
    for (const auto& pane : views)
        if (&pane != v && (pane.cursor.visible || pane.cursor.seen) &&
            pane.cursor.focus == focus && pane.cursor.row == v->cursor.row)
            other = pane.bounds;
    v->bounds = item_pages::place(v->bounds, {l, t, r, b}, panel.width, panel.height, upward, other);
    panel.x = v->bounds.left;
    panel.y = v->bounds.top;
    if (panel.y < bottom)
        itemtips::preview_bounds(panel.x, v->bounds.right, bottom, v->bounds.bottom);
    const char* name = ashita::resource_item_name(page.item);
    if (name && *name && std::strlen(name) <= 34 &&
        std::all_of(name, name + std::strlen(name), [](unsigned char c) { return c >= 32 && c <= 126; }))
        panel.name = name;
    panel.body = page.text;
    std::snprintf(panel.heading, sizeof panel.heading, "%s   Lv.%u   %s", page.soul, page.level, page.slot);
    std::snprintf(panel.footer, sizeof panel.footer, "Soul %u / %u     Menu  >  %s", static_cast<unsigned>(current),
                  static_cast<unsigned>(v->pages.size()), current == v->pages.size() ? "Base item" : "Next Soul");
    return panel;
}

Panel inspect(const void* control)
{
    // A menu can be destroyed while its node is still present. Keep the
    // exception boundary outside C++ objects with non-trivial destructors.
    __try {
        return inspect_live(control);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return {};
    }
}

void Panel::draw() const
{
    if (!body)
        return;
    short bounds[] = {static_cast<short>(x), static_cast<short>(y),
                      static_cast<short>(x + width), static_cast<short>(y + height)};
    const hudwin::Scaled scaled(control);
    listtext::PanelScale transform;
    double scale = 1, ox = 0, oy = 0;
    if (control && hudwin::scaled(control, scale, ox, oy)) {
        transform = {static_cast<float>(scale), static_cast<float>(ox), static_cast<float>(oy)};
        transform.apply(bounds);
    }
    const listtext::Window window(bounds, transform);
    const menu_draw::Frame box{width, height, 1};
    vanacore_gfx_window_drawing(1);
    frame(&box, x, y, 1.0f, 1.0f, white, 0, 0);
    text(x + 10, y + 5, name ? name : "Equipment", white);
    text(x + 10, y + 23, heading, gold);
    int top = y + 41;
    if (extra[0] != '\0') {
        bool first_line = true;
        for (std::string_view rest(extra); !rest.empty(); top += 16) {
            const auto line = rest.substr(0, rest.find('\n'));
            char buf[64]{};
            std::memcpy(buf, line.data(), std::min(line.size(), sizeof buf - 1));
            text(x + 10, top, buf, first_line ? gold : white);
            first_line = false;
            rest.remove_prefix(std::min(rest.size(), line.size() + 1));
        }
    }
    for (std::string_view rest(body); !rest.empty(); top += 16) {
        const auto line = rest.substr(0, rest.find('\n'));
        char buf[64]{};
        std::memcpy(buf, line.data(), std::min(line.size(), sizeof buf - 1));
        text(x + 10, top, buf, white);
        rest.remove_prefix(std::min(rest.size(), line.size() + 1));
    }
    text(x + 10, top + 2, footer, gold);
    vanacore_gfx_window_drawing(0);
    chat::raise_panel(bounds);
}
} // namespace vanacore::soulspire::item_preview
