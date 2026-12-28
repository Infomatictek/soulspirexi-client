#include "levels.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "../chat.hpp"
#include "../configmenu.hpp"
#include "../hudwin.hpp"
#include "../listtext.hpp"
#include "../game.hpp"
#include "../gameui.hpp"
#include "../log.hpp"
#include "../../gfx/vanacore_gfx.h"
#include "../menu_draw.hpp"
#include "../packets.hpp"
#include "../scan.hpp"
#include "../uispace.hpp"
#include "state.hpp"

namespace vanacore::soulspire::levels {
namespace {

constexpr const char* names[jobs] = {"WAR", "MNK", "WHM", "BLM", "RDM", "THF", "PLD", "DRK", "BST", "BRD", "RNG",
                                     "SAM", "NIN", "DRG", "SMN", "BLU", "COR", "PUP", "DNC", "SCH", "GEO", "RUN"};
constexpr std::uint32_t white = 0x80808080, gold = 0x8080713C, muted = 0x80585858;
menu_draw::FrameDraw frame = nullptr;
menu_draw::DrawString text = nullptr;
const void* resource = nullptr;
const void* menus = nullptr;
int row = 0;
Panel panel;
std::string labels[jobs][3];
bool seen = false;
int detail_x = 0, detail_y = 0;
bool have_detail = false;
const void* suppressed_detail = nullptr; // identity only, never dereferenced
bool detail_seen = false;

// Layout, controller and focus fields shared with gamewin.cpp. Only handle the
// layout we registered, never the same item number in a stock Status menu.
template<class T>
T field(const void* p, std::size_t offset)
{
    T value;
    std::memcpy(&value, static_cast<const char*>(p) + offset, sizeof value);
    return value;
}

bool ours(const void* window)
{
    if (!resource || !window)
        return false;
    auto* layout = field<char*>(window, 4);
    return layout == resource && configmenu::is_soul_levels_layout(layout);
}

std::uint32_t player(int& job)
{
    game::PartyMember members[18]{};
    game::Alliance alliance{};
    if (!game::party(members, alliance) || !members[0].active)
        return 0;
    job = members[0].main_job;
    return members[0].id;
}

bool highlighted(const void* window)
{
    return window && field<const void*>(menus, 0x54) == window && field<int>(window, 0x10) != 0xE &&
           field<short>(window, 0x4C) == row && !gameui::veiled(window) && !gameui::skip(window);
}

void resolve_labels()
{
    for (std::uint8_t j = 1; j <= jobs; ++j)
        for (std::uint8_t b = 1; b <= 3; ++b)
            if (!engine().resolve_label(j, b, true, labels[j - 1][b - 1]))
                labels[j - 1][b - 1] = std::string(names[j - 1]) + " Soul " + std::to_string(b);
}

void render(int x, int y)
{
    char line[48];
    text(x + 10, y + 4, "Soul Levels", white);
    if (panel.state != Panel::ready) {
        const char* message = panel.state == Panel::closed ? "Waiting for character..." :
                              panel.state == Panel::loading ? "Loading Soul Levels..." :
                              panel.state == Panel::timeout ? "No reply. Confirm to retry." : "Soul progression unavailable.";
        text(x + 10, y + 26, message, white);
        return;
    }
    std::snprintf(line, sizeof line, "%d / %d", panel.page + 1, pages);
    text(x + 201, y + 4, line, white);
    const int first = panel.page * per_page;
    int top = y + 24;
    for (int j = first; j < std::min(first + per_page, jobs); ++j) {
        text(x + 10, top, names[j], gold);
        const auto& job = panel.rows[j];
        for (int b = 0; b < 3; ++b) {
            const bool equipped = job.equipped == b + 1;
            const int level = job.level[b];
            const auto colour = equipped ? gold : level ? white : muted;
            if (equipped)
                text(x + 47, top, "*", gold);
            text(x + 60, top, labels[j][b].c_str(), colour);
            std::snprintf(line, sizeof line, "%02d", level);
            text(x + 222, top, level ? line : "--", colour);
            top += 16;
        }
        top += 2;
    }
    text(x + 10, y + 276, "* Equipped     -- Locked", gold);
}

} // namespace

bool prepare()
{
    const auto game = GetModuleHandleW(L"FFXiMain.dll");
    if (!game || !uispace::find(game))
        return false;
    text = reinterpret_cast<menu_draw::DrawString>(scan::find(game, menu_draw::kDrawString));
    frame = reinterpret_cast<menu_draw::FrameDraw>(scan::find(game, menu_draw::kFrameDraw));
    return text && frame;
}

void bind(const void* layout, int item, const void* manager)
{
    panel.close();
    seen = have_detail = detail_seen = false;
    suppressed_detail = nullptr;
    resource = layout;
    menus = manager;
    row = item;
}

bool input(const void* window, int event, int item)
{
    if (!ours(window))
        return false;
    if (item != row) {
        panel.close();
        return false;
    }
    int job = 0;
    const auto id = player(job);
    return panel.input(event, id, job);
}

bool replaces_detail(const void* window, const char* layout)
{
    if (!resource || !window || !layout || !status_detail({layout + 0x46, 16}))
        return false;
    const bool closing = field<int>(window, 0x10) == 0xE;
    // The manager gives focus back before the old detail has finished shrinking.
    if (closing && suppressed_detail == window) {
        detail_seen = true;
        return true;
    }
    const auto* current = field<const void*>(menus, 0x54);
    if (!ours(current) || hudwin::status_menu_hidden(static_cast<const char*>(resource)))
        return false;
    const int left = field<short>(window, 0x3A), top = field<short>(window, 0x3C);
    if (!closing && field<short>(window, 0x3E) > left && field<short>(window, 0x40) > top) {
        detail_x = left;
        detail_y = top;
        have_detail = detail_seen = true;
    }
    if (!highlighted(current)) {
        if (window == suppressed_detail)
            suppressed_detail = nullptr;
        return false;
    }
    suppressed_detail = window;
    detail_seen = true;
    return true;
}

void draw(void* window)
{
    if (!ours(window))
        return;
    if (field<int>(window, 0x10) != 0xE && field<const void*>(menus, 0x54) == window)
        configmenu::soul_levels_help(window, row);
    if (!highlighted(window)) {
        panel.close();
        return;
    }
    seen = true;
    int job = 0;
    const auto id = player(job);
    panel.highlight(id, job);

    // Keep the native detail position across row changes in either draw order.
    constexpr menu_draw::Frame box{252, 298, 1};
    int l, t, r, b;
    if (!uispace::area(l, t, r, b) || r - l < box.width || b - t < box.height)
        return;
    const int x = std::clamp(have_detail ? detail_x : l + 130, l, r - box.width);
    const int y = std::clamp(have_detail ? detail_y : t + 48, t, b - box.height);
    const short bounds[] = {static_cast<short>(x), static_cast<short>(y),
                            static_cast<short>(x + box.width), static_cast<short>(y + box.height)};
    const listtext::Window text_window(bounds);
    vanacore_gfx_window_drawing(1);
    frame(&box, x, y, 1.0f, 1.0f, white, 0, 0);
    render(x, y);
    vanacore_gfx_window_drawing(0);
    chat::raise_panel(bounds);
}

void on_frame()
{
    static ULONGLONG next_check = 0;
    const auto now = GetTickCount64();
    if (now >= next_check) {
        configmenu::ensure_soul_levels();
        next_check = now + 500;
    }
    if (!seen && panel.state != Panel::closed)
        panel.close();
    if (!detail_seen) {
        suppressed_detail = nullptr;
        if (!seen)
            have_detail = false;
    }
    seen = detail_seen = false;
    if (panel.due(now)) {
        if (panel.attempts == 1) {
            resolve_labels();
            log::write(L"Soul Levels: requesting the highlighted Status preview");
        }
        const auto bytes = request(panel.sequence);
        vanacore::packets::inject(false, 0x11F, static_cast<std::uint32_t>(bytes.size()), bytes.data());
    }
}

bool incoming(std::uint16_t id, const std::uint8_t* data, std::size_t length)
{
    if (id == 0x00A || id == 0x00B) {
        panel.close();
        seen = have_detail = detail_seen = false;
        suppressed_detail = nullptr;
    }
    return id == 0x1FD && panel.receive(data, length);
}

} // namespace vanacore::soulspire::levels
