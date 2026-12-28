#include "levels.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "../configmenu.hpp"
#include "../game.hpp"
#include "../gameui.hpp"
#include "../hudwin.hpp"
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

void render(int x, int y)
{
    char line[48];
    text(x + 14, y + 10, "Soul Levels", gold);
    if (panel.state != Panel::ready) {
        const char* message = panel.state == Panel::loading ? "Loading Soul Levels..." :
                              panel.state == Panel::timeout ? "No reply. Confirm to retry." : "Soul progression unavailable.";
        text(x + 14, y + 37, message, white);
        return;
    }
    std::snprintf(line, sizeof line, "%d / %d", panel.page + 1, pages);
    text(x + 221, y + 10, line, white);
    const int first = panel.page * per_page;
    int top = y + 34;
    for (int j = first; j < std::min(first + per_page, jobs); ++j) {
        text(x + 14, top, names[j], gold);
        const auto& job = panel.rows[j];
        for (int b = 0; b < 3; ++b) {
            const bool equipped = job.equipped == b + 1;
            const int level = job.level[b];
            const auto colour = equipped ? gold : level ? white : muted;
            if (equipped)
                text(x + 53, top, "*", gold);
            text(x + 66, top, labels[j][b].c_str(), colour);
            std::snprintf(line, sizeof line, "%02d", level);
            text(x + 241, top, level ? line : "--", colour);
            top += 16;
        }
        top += 5;
    }
    text(x + 14, y + 302, "* Equipped     -- Locked", gold);
    text(x + 14, y + 320, "Page with Left / Right", white);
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
    const auto previous = panel.sequence;
    const bool handled = panel.input(event, id, job);
    if (previous != panel.sequence) {
        for (std::uint8_t j = 1; j <= jobs; ++j)
            for (std::uint8_t b = 1; b <= 3; ++b)
                if (!engine().resolve_label(j, b, true, labels[j - 1][b - 1]))
                    labels[j - 1][b - 1] = std::string(names[j - 1]) + " Soul " + std::to_string(b);
    }
    return handled;
}

void draw(const void* window)
{
    if (panel.state == Panel::closed || !ours(window))
        return;
    int job = 0;
    if (gameui::veiled(window) || field<int>(window, 0x10) == 0xE || field<short>(window, 0x4C) != row ||
        field<const void*>(menus, 0x54) != window || player(job) != panel.owner) {
        panel.close();
        return;
    }
    seen = true;
    constexpr menu_draw::Frame box{276, 346, 1};
    int l, t, r, b;
    if (!uispace::area(l, t, r, b) || r - l < box.width || b - t < box.height)
        return;
    int left = field<short>(window, 0x3A), right = field<short>(window, 0x3E), top = field<short>(window, 0x3C);
    double scale, ox, oy;
    if (hudwin::scaled(window, scale, ox, oy)) {
        left = static_cast<int>(std::lround(ox + (left - ox) * scale));
        right = static_cast<int>(std::lround(ox + (right - ox) * scale));
        top = static_cast<int>(std::lround(oy + (top - oy) * scale));
    }
    const int x = std::clamp(left - l >= box.width + 4 ? left - box.width - 4 : right + 4, l, r - box.width);
    const int y = std::clamp(top, t, b - box.height);
    vanacore_gfx_window_drawing(1);
    frame(&box, x, y, 1.0f, 1.0f, white, 0, 0);
    render(x, y);
    vanacore_gfx_window_drawing(0);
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
    seen = false;
    if (panel.due(now)) {
        const auto bytes = request(panel.sequence);
        vanacore::packets::inject(false, 0x11F, static_cast<std::uint32_t>(bytes.size()), bytes.data());
    }
}

bool incoming(std::uint16_t id, const std::uint8_t* data, std::size_t length)
{
    if (id == 0x00A || id == 0x00B)
        panel.close();
    return id == 0x1FD && panel.receive(data, length);
}

} // namespace vanacore::soulspire::levels
