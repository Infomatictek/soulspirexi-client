#pragma once

#include <windows.h>
#include <Xinput.h>

#include <atomic>
#include <cstring>
#include <mutex>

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

    static XInput load()
    {
        XInput api;
        api.module = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!api.module)
            return {};
        api.read = reinterpret_cast<decltype(read)>(GetProcAddress(api.module, "XInputGetState"));
        api.vibrate = reinterpret_cast<decltype(vibrate)>(GetProcAddress(api.module, "XInputSetState"));
        if (api.read && api.vibrate)
            return api;
        FreeLibrary(api.module);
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

// XInput 1.4 is shared with Gamepad Test and plugins. Apply the game's focus switch only
// to its own reads and motor requests. Remember the last vibration, as XInputEnable does.
struct GameInput {
    const XInput api;
    std::atomic<bool> active{true};
    std::mutex motors;
    XINPUT_VIBRATION requested[XUSER_MAX_COUNT]{};

    DWORD read(DWORD user, void* state) const
    {
        if (!state)
            return ERROR_BAD_ARGUMENTS;
        XINPUT_STATE sample{};
        const DWORD status = api.read ? api.read(user, &sample) : ERROR_DEVICE_NOT_CONNECTED;
        if (status != ERROR_SUCCESS || !active.load())
            sample = {};
        std::memcpy(state, &sample, sizeof sample);
        return status;
    }

    DWORD vibrate(DWORD user, XINPUT_VIBRATION* value)
    {
        if (!value || user >= XUSER_MAX_COUNT)
            return ERROR_BAD_ARGUMENTS;
        if (!api.vibrate)
            return ERROR_DEVICE_NOT_CONNECTED;
        const std::lock_guard guard(motors);
        XINPUT_VIBRATION output = active.load() ? *value : XINPUT_VIBRATION{};
        const DWORD status = api.vibrate(user, &output);
        requested[user] = status == ERROR_SUCCESS ? *value : XINPUT_VIBRATION{};
        return status;
    }

    void enable(bool on)
    {
        const std::lock_guard guard(motors);
        if (active.exchange(on) != on && api.vibrate) {
            for (DWORD user = 0; user < XUSER_MAX_COUNT; ++user) {
                auto& value = requested[user];
                if (value.wLeftMotorSpeed || value.wRightMotorSpeed) {
                    XINPUT_VIBRATION output = on ? value : XINPUT_VIBRATION{};
                    if (api.vibrate(user, &output) != ERROR_SUCCESS)
                        value = {};
                }
            }
        }
    }
};

inline GameInput& game_input()
{
    static GameInput game{system_xinput()};
    return game;
}

// FFXI calls the wrapper with caller stack cleanup. Windows XInput uses WINAPI.
inline DWORD __cdecl get_state(DWORD user, void* state)
{
    return game_input().read(user, state);
}

inline DWORD __cdecl set_state(DWORD user, XINPUT_VIBRATION* vibration)
{
    return game_input().vibrate(user, vibration);
}

inline DWORD __cdecl enable(BOOL enabled)
{
    game_input().enable(enabled != FALSE);
    return 1; // FFXI expects success even though Windows returns void.
}

} // namespace vanacore::input::compat
