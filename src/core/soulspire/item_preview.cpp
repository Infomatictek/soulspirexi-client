#include "item_preview.hpp"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../chat.hpp"
#include "../compat/ashita/host.hpp"
#include "../gameui.hpp"
#include "../hudwin.hpp"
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
unsigned next_view = 0;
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
    if (!enabled() || !hooks_ready || !chat::menu_draw_ready()) {
        if (ready)
            for (auto& v : views)
                v = {};
        ready = false;
        return;
    }
    static bool attempted = false;
    if (!attempted) {
        attempted = true;
        const auto game = GetModuleHandleW(L"FFXiMain.dll");
        if (game && uispace::find(game) && gameui::enable_menu_input()) {
            frame = reinterpret_cast<menu_draw::FrameDraw>(scan::find(game, menu_draw::kFrameDraw));
            text = reinterpret_cast<menu_draw::DrawString>(scan::find(game, menu_draw::kDrawString));
        }
        log::write(frame && text ? L"Soulspire: equipment preview pages ready" :
                                   L"Soulspire: equipment previews unavailable, preserving native details");
    }
    ready = frame && text;
}

bool base_jobs(std::uint16_t id, unsigned& level, std::uint32_t& jobs)
{
    if (!ready || item_pages::lookup(id).empty())
        return false;
    item_pages::repurposed(id, level, jobs);
    return true;
}

bool rebuild(const char* details, std::uint8_t* rows, char& native_page)
{
    if (!ready)
        return false;
    View* v = find(details);
    if (rows[0] != 1) {
        if (v)
            *v = {};
        return false;
    }
    if (!v) {
        v = &views[next_view++ % std::size(views)];
        *v = {};
        v->details = details;
    }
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
        const char* description = ashita::resource_item_description(item);
        v->lines = item_pages::base_lines(item, description ? description : "");
    }
    const auto filtered = item_pages::base_rows(rows, v->lines);
    std::copy(filtered.begin(), filtered.end(), rows);
    return true;
}

void prepared(const char* details, std::uint8_t* rows, bool merged, unsigned limit)
{
    if (auto* v = ready ? find(details) : nullptr)
        v->prepare(rows, merged, limit);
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
// visible single-page preview owned by the exact focused list and cursor.
// In a multi-page comparison let the game's paired Flip handler drive both.
bool menu(const void* focused, int row, std::string_view layout)
{
    return ready && item_pages::turn_visible(views, focused, row, layout);
}

Panel inspect(const void* control)
{
    Panel panel;
    if (!ready || gameui::veiled(control))
        return panel;
    const auto* details = field<const char*>(control, 0x0c);
    auto* v = details ? find(details) : nullptr;
    if (!v)
        return panel;
    if (field<int>(control, 0x10) == 0xe || selected(details) != v->cursor.selection) {
        *v = {};
        return panel;
    }
    const auto* manager = hudwin::manager();
    const auto* focus = manager ? field<const char*>(manager, 0x54) : nullptr;
    v->cursor.show(focus, focus ? field<short>(focus, 0x4c) : -1);
    const auto current = v->cursor.page;
    if (!current || current > v->pages.size())
        return panel;
    const auto& page = v->pages[current - 1];
    int l, t, r, b;
    if (!uispace::area(l, t, r, b))
        return panel;
    const int left = field<short>(control, 0x3a), top = field<short>(control, 0x3c);
    const int right = field<short>(control, 0x3e), bottom = field<short>(control, 0x40);
    const int lines = 1 + static_cast<int>(std::count(page.text, page.text + std::strlen(page.text), '\n'));
    panel.width = std::min(366, r - l);
    panel.height = 64 + 16 * lines;
    if (panel.width < 300 || panel.height > b - t || bottom <= top || right <= left)
        return {};
    panel.x = std::clamp(left, l, r - panel.width);
    panel.y = std::clamp(top, t, b - panel.height);
    panel.name = ashita::resource_item_name(page.item);
    panel.body = page.text;
    std::snprintf(panel.heading, sizeof panel.heading, "%s   Lv.%u   %s", page.soul, page.level, page.slot);
    std::snprintf(panel.footer, sizeof panel.footer, "Soul %u / %u     Menu  >  %s", static_cast<unsigned>(current),
                  static_cast<unsigned>(v->pages.size()), current == v->pages.size() ? "Base item" : "Next Soul");
    return panel;
}

void Panel::draw() const
{
    if (!body)
        return;
    const short bounds[] = {static_cast<short>(x), static_cast<short>(y),
                            static_cast<short>(x + width), static_cast<short>(y + height)};
    const listtext::Window window(bounds);
    const menu_draw::Frame box{width, height, 1};
    vanacore_gfx_window_drawing(1);
    frame(&box, x, y, 1.0f, 1.0f, white, 0, 0);
    text(x + 10, y + 5, name ? name : "Equipment", white);
    text(x + 10, y + 23, heading, gold);
    int top = y + 41;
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
