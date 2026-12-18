#pragma once

#include <windows.h>
#include <Xinput.h>

#include <cstring>

namespace vanacore::input::compat {

// Only a failed load of the game's controller wrapper qualifies. Keep ordinary loader
// errors (including a bad image or access denial) visible to the caller.
inline bool missing_wrapper(const char* path, DWORD error)
{
    if (!path || error != ERROR_MOD_NOT_FOUND)
        return false;
    const char* name = path;
    for (auto p = path; *p; ++p)
        if (*p == '\\' || *p == '/')
            name = p + 1;
    return _stricmp(name, "xinputdll.dll") == 0;
}

// Windows 8+ ships XInput 1.4. Resolve it lazily so missing system support never prevents startup.
struct XInput {
    HMODULE module = nullptr;
    decltype(&XInputGetState) read = nullptr;
    decltype(&XInputSetState) vibrate = nullptr;
    decltype(&XInputEnable) enable = nullptr;

    static XInput load()
    {
        const auto dll = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll)
            return {};
        XInput api{dll, reinterpret_cast<decltype(read)>(GetProcAddress(dll, "XInputGetState")),
                   reinterpret_cast<decltype(vibrate)>(GetProcAddress(dll, "XInputSetState")),
                   reinterpret_cast<decltype(enable)>(GetProcAddress(dll, "XInputEnable"))};
        if (api.read && api.vibrate && api.enable)
            return api;
        FreeLibrary(dll);
        return {};
    }

    // Keep one reference for the function pointers. Each successful game load gets its own
    // reference, which FFXI can release normally even if it later reopens the controller.
    HMODULE acquire() const
    {
        HMODULE result = nullptr;
        if (module)
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(module), &result);
        return result;
    }
};

inline const XInput& system_xinput()
{
    static const XInput api = XInput::load();
    return api;
}

inline HMODULE load_wrapper(LPCSTR path, decltype(&LoadLibraryA) load, bool& fallback)
{
    fallback = false;
    if (const auto original = load(path))
        return original;
    const DWORD error = GetLastError();
    if (missing_wrapper(path, error)) {
        if (const auto game_ref = system_xinput().acquire()) {
            fallback = true;
            return game_ref;
        }
    }
    SetLastError(error);
    return nullptr;
}

// FFXI calls the wrapper with caller stack cleanup. Windows XInput uses WINAPI.
inline DWORD __cdecl get_state(DWORD user, void* state)
{
    if (!state)
        return ERROR_BAD_ARGUMENTS;
    auto* out = static_cast<XINPUT_STATE*>(state);
    *out = {};
    return system_xinput().read(user, out);
}

inline DWORD __cdecl set_state(DWORD user, XINPUT_VIBRATION* vibration)
{
    return vibration ? system_xinput().vibrate(user, vibration) : ERROR_BAD_ARGUMENTS;
}

inline void __cdecl enable(BOOL enabled)
{
    system_xinput().enable(enabled);
}

} // namespace vanacore::input::compat
