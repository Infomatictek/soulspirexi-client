#pragma once

#include <cstdint>

namespace vanacore::menu_draw {

// YkDrawString (FUN_101c7ee0, __cdecl: x, y, text, colour; where the text ended): font 0 at full size, through the
// scaled one: mov eax,[esp+10h]; mov ecx,[esp+0Ch]; mov edx,[esp+8]; push 0; push 1.0; push 1.0; push eax; ...; call;
// add esp,1Ch; ret
constexpr char kDrawString[] = "8B 44 24 10 8B 4C 24 0C 8B 54 24 08 6A 00 68 00 00 80 3F 68 00 00 80 3F 50 8B 44 24 14 "
                               "51 52 50 E8 ?? ?? ?? ?? 83 C4 1C C3";
// The game's window frame (FUN_10233040, __thiscall on a frame, ret 1Ch: x, y, scale across, scale down (about its middle),
// colour, 0 (the window's flags: 8, 44h), 0 (non-zero: the background alone)): every window's background and border, nine
// pieces of the menu resource, the corners 24 units. A frame is {width, height, kind}; the window draw (0x101173D0) calls this
// for a layout's frame piece (its +4: the Equipment window's {182, its height, 1}). Seen live 2026-11-06.
constexpr char kFrameDraw[] = "83 EC 08 53 55 56 8B F1 DB 44 24 18 8B 06 33 DB D1 E8 89 44 24 0C 89 5C 24 10 DF 6C 24 0C D9 44 24 "
                              "20 D8 25 ?? ?? ?? ?? 57 DE C9 DE E9 E8";
struct Frame {
    int width, height, kind; // kind: the background's piece (non-zero: the 9th, the Equipment window's)
};

using DrawString = int(__cdecl*)(int x, int y, const char* text, std::uint32_t colour);
using FrameDraw = void(__thiscall*)(const Frame* frame, int x, int y, float sx, float sy, std::uint32_t colour, int flags, int bare);

} // namespace vanacore::menu_draw
