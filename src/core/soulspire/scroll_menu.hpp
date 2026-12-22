#pragma once

#include "state.hpp"

#include <cstdint>
#include <cstring>

namespace vanacore::soulspire::hooks {
namespace {

std::uintptr_t g_row_stock = 0;
std::uintptr_t g_row_visible = 0;

// The Ranged filter has already included these rows. The Equipment
// colour callback would return transparent before comparing eligibility
// because spell scrolls have no equipment level or slot fields.
bool __stdcall soul_show_scroll_row(const std::uint8_t* controller, const std::uint8_t* row,
                                    const std::uint8_t* parsed) noexcept
{
    if (!controller || !row || !parsed)
        return false;
    std::uint16_t item = 0;
    std::memcpy(&item, parsed + 0x14B0, sizeof item);
    if (!ranged_slots::is_spellfletcher_scroll(item))
        return false;
    std::uint32_t bag = 0;
    std::memcpy(&bag, controller + 0x10, sizeof bag);
    if (!engine().show_scroll_row(bag, row[2], item))
        return false;
    engine().increment_hook_hit("equipment_scroll_list");
    return true;
}

__declspec(naked) void thunk_equipment_row()
{
    __asm {
        push ebx
        mov ebx, [esp + 0x0C]
        push esi
        push edi
        mov esi, ecx
        mov eax, [esp + 0x10]
        push ebx
        push eax
        push esi
        call soul_show_scroll_row
        mov ecx, esi
        test al, al
        jnz show_scroll
        jmp dword ptr [g_row_stock]
    show_scroll:
        jmp dword ptr [g_row_visible]
    }
}

} // namespace
} // namespace vanacore::soulspire::hooks
