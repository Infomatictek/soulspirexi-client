#pragma once
#include "equipment.hpp"
#include "state.hpp"
#include <imgui.h>

namespace vanacore::soulspire::equipment {
inline void draw_panel(bool shown) {
    static Selection selection;
    const auto id = inspected.exchange(0);
    if (!id || !shown || !engine().enabled()) {
        visible.store(false);
        selection.focus(0, 0, 0, 0);
        return;
    }
    const auto soul = engine().active_soul();
    selection.focus(soul.equipment_current() ? id : 0, soul.known ? soul.job : 0, soul.known ? soul.branch : 0, soul.character_id);
    visible.store(selection.row != nullptr);
    if (!selection.row)
        return;
    const auto& p = *selection.row;
    const bool active = selection.active(soul.effective_level);
    const auto& io = ImGui::GetIO();
    if (shortcut(true, io.KeyCtrl, io.KeyAlt, io.KeyShift, io.WantTextInput) && ImGui::IsKeyPressed(ImGuiKey_F8, false))
        selection.toggle();

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 18.f, 120.f), ImGuiCond_FirstUseEver, ImVec2(1.f, 0.f));
    if (ImGui::Begin("Soul equipment###SoulspireEquipment", nullptr,
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing)) {
        if (ImGui::Button(selection.expanded ? "Original item  [Ctrl+F8]" : "Soul preview  [Ctrl+F8]"))
            selection.toggle();
        if (selection.expanded) {
            ImGui::Text("%s   Lv.%u", p.name, p.level);
            ImGui::Text("%s%s / %s", p.soul, active ? "" : " preview",
                p.fit == "H" ? "Heavy Artillery" : p.fit == "R" ? "Rapid Fire" : "Magical Penetration");
            ImGui::Text("Magic power %u   Delay %u   13y", p.power, p.delay);
            ImGui::TextUnformatted("Matching enchantment: shot damage +5%");
            if (p.heavy) ImGui::Text("Heavy shot damage +%u%%", p.heavy);
            if (p.rapid) ImGui::Text("Extra shot chance +%u pts", p.rapid);
            if (p.extra) ImGui::Text("On hit: %u%% additional Light damage chance", p.extra);
            if (p.divine) ImGui::Text("Divine Magic skill +%u", p.divine);
            if (p.trait == "crit") ImGui::Text("Magic critical damage +%u%%", p.value);
            if (p.trait == "impact") ImGui::Text("Empowered damage +%u%%", p.value);
            if (p.trait == "tp") ImGui::Text("Store TP +%u", p.value);
            if (p.trait == "ws") ImGui::Text("Magical staff WS damage +%u%%", p.value);
            if (p.trait == "mp") ImGui::Text("Recovery yield +%u%%", p.value);
            if (p.trait == "acc") ImGui::Text("Magic Accuracy +%u", p.value);
            if (p.trait == "resist") ImGui::Text("Extra magic defense ignored: %u pts", p.value);
            if (p.id == 17586) ImGui::TextUnformatted("Replaces native multi-hit");
        }
    }
    ImGui::End();
}
} // namespace vanacore::soulspire::equipment
