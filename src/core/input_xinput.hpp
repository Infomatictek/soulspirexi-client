#pragma once

// Included inside input.cpp alongside input_background.hpp.
// ---- XInput, through FFXI's xinputdll.dll --------------------------------------------------

// FFXiMain.dll looks these up with GetProcAddress. They are __cdecl, not WINAPI.
using XInputGetStateFn = DWORD(__cdecl*)(DWORD user, void* state);

decltype(&LoadLibraryA) g_load_library = nullptr;
std::atomic<HMODULE> g_xinput_fallback{nullptr};
decltype(&GetProcAddress) g_get_proc_address = nullptr;
XInputGetStateFn g_xinput_get_state = nullptr;
std::atomic<bool> g_logged_xinput_off{false};

DWORD __cdecl xinput_get_state(DWORD, void* state)
{
    once(g_logged_xinput_off, L"XInput reports no controllers (gamepad.disableenumeration=1 or gamepad.disable=1)");
    if (state != nullptr)
        std::memset(state, 0, 16); // XINPUT_STATE, cleared as xinputdll.dll does
    return ERROR_DEVICE_NOT_CONNECTED;
}

// The game's XInput reads: plugins' and addons' controller events (gamepad.cpp)
// A controller that isn't there is slow to ask about, and the game asks every frame: once it says not connected, the
// next reads of that slot answer the same for kXInputAbsentMs without asking (a pad plugged in is found within that).
constexpr ULONGLONG kXInputAbsentMs = 2000;
std::atomic<ULONGLONG> g_xinput_absent_until[4]{};
std::atomic<ULONGLONG> g_xinput_read_at[4]{}; // when the game last read a connected pad from each slot (/vana's "In use")

DWORD read_controller(DWORD user, void* state, XInputGetStateFn read)
{
    if (g_pads_off.load(std::memory_order_relaxed))
        return xinput_get_state(user, state);
    const bool tracked = user < 4;
    if (tracked && state != nullptr && GetTickCount64() < g_xinput_absent_until[user].load(std::memory_order_relaxed)) {
        std::memset(state, 0, 16); // XINPUT_STATE, cleared as xinputdll.dll does
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    const DWORD result = read(user, state);
    if (tracked)
        g_xinput_absent_until[user].store(result == ERROR_DEVICE_NOT_CONNECTED ? GetTickCount64() + kXInputAbsentMs : 0,
                                          std::memory_order_relaxed);
    if (result == ERROR_SUCCESS && tracked)
        g_xinput_read_at[user].store(GetTickCount64(), std::memory_order_relaxed);
    if (result == ERROR_SUCCESS && state != nullptr) {
        if (controllers_quiet()) {
            // XINPUT_STATE: the packet number, then the pad, let go. A different packet number, so a reader that skips
            // an unchanged one sees the change.
            auto* bytes = static_cast<BYTE*>(state);
            DWORD packet = 0;
            std::memcpy(&packet, bytes, sizeof packet);
            ++packet;
            std::memcpy(bytes, &packet, sizeof packet);
            std::memset(bytes + sizeof packet, 0, 12);
        }
        gamepad::on_xinput_state(user, state);
    }
    return result;
}

DWORD __cdecl xinput_read(DWORD user, void* state)
{
    return read_controller(user, state, g_xinput_get_state);
}

HMODULE WINAPI load_game_library(LPCSTR path)
{
    bool fallback;
    const auto module = compat::load_wrapper(path, g_load_library, fallback);
    if (fallback && !g_xinput_fallback.exchange(module))
        log::write(L"Input: FFXI controller wrapper unavailable, using Windows XInput 1.4");
    return module;
}

DWORD __cdecl fallback_read(DWORD user, void* state)
{
    return read_controller(user, state, &compat::get_state);
}

FARPROC WINAPI get_proc_address(HMODULE module, LPCSTR name)
{
    if (module && module == g_xinput_fallback.load() && !IS_INTRESOURCE(name)) {
        if (std::strcmp(name, "XInputGetState_") == 0)
            return reinterpret_cast<FARPROC>(g_settings.disable_enumeration ? &xinput_get_state : &fallback_read);
        if (std::strcmp(name, "XInputSetState_") == 0)
            return reinterpret_cast<FARPROC>(&compat::set_state);
        if (std::strcmp(name, "XInputEnable_") == 0)
            return reinterpret_cast<FARPROC>(&compat::enable);
    }
    const FARPROC proc = g_get_proc_address(module, name);
    if (proc == nullptr || IS_INTRESOURCE(name))
        return proc;
    if (g_settings.disable_enumeration && std::strcmp(name, "XInputGetState_") == 0)
        return reinterpret_cast<FARPROC>(static_cast<XInputGetStateFn>(&xinput_get_state));
    if (std::strcmp(name, "XInputGetState_") == 0) {
        g_xinput_get_state = reinterpret_cast<XInputGetStateFn>(proc);
        return reinterpret_cast<FARPROC>(static_cast<XInputGetStateFn>(&xinput_read));
    }
    return proc;
}
