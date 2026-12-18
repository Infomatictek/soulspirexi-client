#pragma once

// Included in settings_test.cpp after check().
HMODULE WINAPI missing_library(LPCSTR)
{
    SetLastError(ERROR_MOD_NOT_FOUND);
    return nullptr;
}

HMODULE WINAPI working_library(LPCSTR)
{
    return GetModuleHandleW(nullptr);
}

DWORD WINAPI fake_read(DWORD user, XINPUT_STATE* state) noexcept
{
    state->Gamepad.wButtons = XINPUT_GAMEPAD_A;
    state->Gamepad.sThumbLX = -1234;
    return user == 0 ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}

XINPUT_VIBRATION last_output{};

DWORD WINAPI fake_vibrate(DWORD user, XINPUT_VIBRATION* value) noexcept
{
    last_output = *value;
    *value = {}; // The API takes a mutable pointer. Verify the caller retains its original request.
    return user == 0 ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}

void check_xinput()
{
    {
        using namespace vanacore::input::compat;
        check(missing_wrapper("C:/Game/xinputdll.dll", ERROR_MOD_NOT_FOUND) &&
                  missing_wrapper("C:\\Game\\XInputDLL.DLL", ERROR_MOD_NOT_FOUND) &&
                  !missing_wrapper("notxinputdll.dll", ERROR_MOD_NOT_FOUND) &&
                  !missing_wrapper("XInput1_3.dll", ERROR_MOD_NOT_FOUND) &&
                  !missing_wrapper("xinputdll.dll", ERROR_BAD_EXE_FORMAT) &&
                  !missing_wrapper("xinputdll.dll", ERROR_ACCESS_DENIED) &&
                  !missing_wrapper(nullptr, ERROR_MOD_NOT_FOUND),
              "fallback limited to a missing FFXI XInput wrapper dependency");
        const auto& api = system_xinput();
        bool fallback;
        check(load_wrapper("xinputdll.dll", &working_library, fallback) == GetModuleHandleW(nullptr) && !fallback,
              "original game library takes priority");
        check(!load_wrapper("other.dll", &missing_library, fallback) && GetLastError() == ERROR_MOD_NOT_FOUND && !fallback,
              "unrelated missing library preserves loader error");
        const auto first = load_wrapper("xinputdll.dll", &missing_library, fallback);
        check(first && fallback, "simulated missing XInput 1.3 uses Windows XInput");
        if (first)
            FreeLibrary(first);
        const auto second = load_wrapper("xinputdll.dll", &missing_library, fallback);
        check(first && first == second && first == api.module, "XInput 1.4 available to repeated game loads");
        if (second)
            FreeLibrary(second);
        check(api.read && api.vibrate && GetModuleHandleW(L"xinput1_4.dll") == api.module,
              "system XInput survives game unload");
    }
    using namespace vanacore::input::compat;
    XInput fake;
    fake.read = &fake_read;
    fake.vibrate = &fake_vibrate;
    GameInput game{fake};
    XINPUT_STATE state{};
    XINPUT_VIBRATION motors{321, 456};
    check(game.read(0, nullptr) == ERROR_BAD_ARGUMENTS && game.vibrate(0, nullptr) == ERROR_BAD_ARGUMENTS,
          "null XInput buffers rejected");
    check(game.vibrate(0, &motors) == ERROR_SUCCESS && last_output.wRightMotorSpeed == 456, "vibration forwarded");
    game.enable(false);
    check(!last_output.wRightMotorSpeed && motors.wRightMotorSpeed == 456, "losing focus stops vibration");
    check(game.read(0, &state) == ERROR_SUCCESS && !state.Gamepad.wButtons &&
              fake.read(0, &state) == ERROR_SUCCESS && state.Gamepad.wButtons == XINPUT_GAMEPAD_A,
          "only game input is muted");
    motors.wLeftMotorSpeed = 123;
    check(game.vibrate(0, &motors) == ERROR_SUCCESS && !last_output.wLeftMotorSpeed,
          "muted game cannot restart vibration");
    game.enable(true);
    check(last_output.wLeftMotorSpeed == 123,
          "regaining focus restores the latest motor request");
    check(game.read(0, &state) == ERROR_SUCCESS && state.Gamepad.sThumbLX == -1234, "stick input restored");
    const XINPUT_STATE empty{};
    check(game.read(1, &state) == ERROR_DEVICE_NOT_CONNECTED && !std::memcmp(&state, &empty, sizeof state),
          "disconnected slot clears stale state");
    const XInput absent{};
    GameInput unavailable{absent};
    check(unavailable.read(0, &state) == ERROR_DEVICE_NOT_CONNECTED &&
              unavailable.vibrate(0, &motors) == ERROR_DEVICE_NOT_CONNECTED,
          "unavailable system API handled safely");
}
