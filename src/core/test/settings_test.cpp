// settings.cpp / ini.cpp: the game's session copy of its settings file (VanaCore.exe's --ini, the launcher's for the
// account, else vanacore.ini). Touches temp files only (TMP/TEMP are pointed at a folder of its own), never the game, a
// vanacore.ini of anyone's or the GPU.
//
//   VanaCore.SettingsTest.exe        exit code 0: every check passed

#include "../../shared/vanacore/tls.hpp"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../ini.hpp"
#include "../loader_startup.hpp"
#include "../loader_trust.hpp"
#include "../registry_policy.hpp"
#include "../settings.hpp"
#include "../xinput_compat.hpp"
#include "../soulspire/echoes_rebrand.hpp"
#include "../soulspire/flintlock_slots.hpp"
#include "../soulspire/input_ownership.hpp"
#include "../soulspire/packets.hpp"
#include "../soulspire/state.hpp"
#include "../../launcher/account.hpp"
#include "../../launcher/login.hpp"
#include "../../launcher/trust.hpp"
#include "../../shared/vanacore/boot_info.hpp"

namespace vanacore::log {
// settings.cpp's log lines, to the console here
void write(const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    wprintf(L"    log: ");
    vwprintf(format, args);
    wprintf(L"\n");
    va_end(args);
}
} // namespace vanacore::log

namespace {

int g_failed = 0;

HMODULE WINAPI missing_library(LPCSTR)
{
    SetLastError(ERROR_MOD_NOT_FOUND);
    return nullptr;
}

HMODULE WINAPI working_library(LPCSTR)
{
    return GetModuleHandleW(nullptr);
}

void check(bool ok, const char* what)
{
    printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++g_failed;
}

std::string read_bytes(const std::wstring& path)
{
    std::string bytes;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return bytes;
    char buffer[4096];
    DWORD read = 0;
    while (ReadFile(file, buffer, sizeof(buffer), &read, nullptr) && read != 0)
        bytes.append(buffer, read);
    CloseHandle(file);
    return bytes;
}

// a UTF-16 file's text (after its byte order mark)
std::wstring read_text(const std::wstring& path)
{
    const std::string bytes = read_bytes(path);
    if (bytes.size() < 2)
        return std::wstring();
    std::wstring text((bytes.size() - 2) / 2, L'\0');
    memcpy(text.data(), bytes.data() + 2, text.size() * 2);
    return text;
}

// What an external editor does: the whole file at once, UTF-16 with its byte order mark as the launcher writes it
void write_utf16(const std::wstring& path, const std::wstring& text)
{
    std::string bytes("\xFF\xFE", 2);
    bytes.append(reinterpret_cast<const char*>(text.data()), text.size() * 2);
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        printf("FAIL: couldn't write a test file\n");
        ++g_failed;
        return;
    }
    DWORD written = 0;
    WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
}

std::wstring value(const std::wstring& path, const wchar_t* section, const wchar_t* key)
{
    wchar_t text[256] = {};
    GetPrivateProfileStringW(section, key, L"<none>", text, 256, path.c_str());
    return text;
}

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool bom(const std::wstring& path)
{
    const std::string bytes = read_bytes(path);
    return bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE;
}

// no comment anywhere: no ; in the file at all (none of these tests' values has one)
bool plain(const std::wstring& path)
{
    const std::wstring text = read_text(path);
    return !text.empty() && text.find(L';') == std::wstring::npos;
}

// settings::tick looks once a second
void next_look()
{
    Sleep(1100);
    vanacore::settings::tick();
}

DWORD WINAPI plain_echo_server(void* p)
{
    SOCKET s = reinterpret_cast<SOCKET>(p);
    SOCKET c = ::accept(s, nullptr, nullptr);
    if (c != INVALID_SOCKET) {
        const char junk[] = "NOT_TLS_PLAINTEXT_BANNER\r\n";
        ::send(c, junk, static_cast<int>(sizeof(junk) - 1), 0);
        closesocket(c);
    }
    return 0;
}

} // namespace

int main()
{
    {
        using namespace vanacore::input::compat;
        check(missing_wrapper("xinputdll.dll", ERROR_MOD_NOT_FOUND) &&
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
        const auto second = load_wrapper("xinputdll.dll", &missing_library, fallback);
        check(first && first == second && first == api.module, "XInput 1.4 available to repeated game loads");
        if (first)
            FreeLibrary(first);
        if (second)
            FreeLibrary(second);
        check(api.read && api.vibrate && api.enable && GetModuleHandleW(L"xinput1_4.dll") == api.module,
              "system XInput survives game unload");
    }
    {
        using namespace vanacore::soulspire;
        EngineState st;
        st.set_enabled(true);
        check(st.load_weapon_config_json(R"({"rules":[{"jobId":1,"branch":2,"minEffectiveLevel":10,"mode":"dual_2h","mainSkillMask":64,"subSkillMask":64}]})"), "Load great axe rules");
        const std::uint32_t cid = 0x12345678;
        std::uint8_t zone[12]{};
        std::memcpy(zone + 4, &cid, sizeof(cid));
        packets::on_incoming(st, 0x00A, zone, sizeof(zone), 100);
        std::uint8_t crys[64]{};
        std::memcpy(crys + 4, "CRYS", 4);
        crys[8] = 1;
        crys[12] = 1;
        crys[13] = 24;
        crys[14] = 75;
        crys[19] = 2;
        packets::on_incoming(st, 0x1FF, crys, sizeof(crys), 110);
        check(st.allows_2h_main_with_sub(6, 18294, 6, 16705), "Equip accepts the two great axes");
        st.record_local_equipped_weapons(18294, 6, 16705, 6);
        check(st.authorizes_sub_main_namespace(cid, 0x005F, 120), "Zone-in actor resolves its equipped Sub model");
        check(!st.authorizes_sub_main_namespace(cid + 1, 0x005F, 120), "Unidentified peer retains stock model resolution");
        packets::on_incoming(st, 0x00B, zone, sizeof(zone), 130);
        check(st.active_soul().character_id == 0, "Zone-out clears the local actor ID");
        packets::on_incoming(st, 0x00A, zone, 7, 140);
        check(st.active_soul().character_id == 0, "Truncated zone-in cannot supply an actor ID");
    }

    namespace settings = vanacore::settings;
    namespace ini = vanacore::ini;

    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring base = std::wstring(temp) + L"VanaCoreSettingsTest." + std::to_wstring(GetCurrentProcessId());
    const std::wstring tmp = base + L"\\tmp";
    CreateDirectoryW(base.c_str(), nullptr);
    CreateDirectoryW(tmp.c_str(), nullptr);
    SetEnvironmentVariableW(L"TMP", tmp.c_str());
    SetEnvironmentVariableW(L"TEMP", tmp.c_str());

    // vanacore.ini as the launcher writes it: comments, a commented-out default, a comment after a value, the credentials
    const std::wstring file = base + L"\\vanacore.ini";
    write_utf16(file, L"; VanaCore's settings\r\n[client]\r\n;ini.upstream=0\r\npol=C:\\Games\\POL\r\nchat.color=#112233\r\n\r\n"
                      L"[server]\r\nuser=someone\r\npassword=secret\r\n\r\n[graphics]\r\n; the master switch\r\n"
                      L"effects=1 ; on by default\r\nrenderer=d3d12\r\n");

    // a copy of a process that ended, left behind
    const std::wstring folder = tmp + L"\\VanaCore";
    CreateDirectoryW(folder.c_str(), nullptr);
    const std::wstring stale = folder + L"\\vanacore.2147483000.ini";
    write_utf16(stale, L"[x]\r\n");
    const std::wstring other = folder + L"\\notes.ini";
    write_utf16(other, L"[x]\r\n");

    // 1. vanacore.ini (no --ini): the copy is made, plain, with the file's settings
    const std::wstring copy = settings::install(file, file);
    check(copy != file, "install returns a path of its own");
    check(copy == folder + L"\\vanacore." + std::to_wstring(GetCurrentProcessId()) + L".ini", "the copy is %TEMP%\\VanaCore\\vanacore.<pid>.ini");
    check(exists(copy), "the copy is there");
    check(!exists(stale), "a copy of a process that has ended is removed");
    check(exists(other), "a file that isn't a copy is left alone");
    check(value(copy, L"client", L"pol") == L"C:\\Games\\POL" && value(copy, L"server", L"password") == L"secret" &&
              value(copy, L"graphics", L"renderer") == L"d3d12",
          "Windows reads the copy as the file");
    check(value(copy, L"graphics", L"effects") == L"1", "a value's comment isn't in the copy (Windows read \"1 ; on by default\")");
    check(plain(copy) && bom(copy), "the copy is plain (no comments), UTF-16 with its byte order mark");
    check(!settings::upstream() && !settings::pending(), "upstream off, nothing pending");
    check(settings::file() == file && settings::shared() == file, "the file and vanacore.ini are one");

    // 2. something else writes the file: the game doesn't see it, and it's pending
    write_utf16(file, L"; VanaCore's settings\r\n[client]\r\n;ini.upstream=0\r\npol=C:\\Games\\POL\r\nchat.color=#112233\r\n\r\n"
                      L"[server]\r\nuser=someone\r\npassword=secret\r\n\r\n[graphics]\r\n; the master switch\r\n"
                      L"effects=0 ; on by default\r\nrenderer=d3d12\r\nantialias=fxaa\r\n");
    check(settings::pending(), "an external write is pending");
    next_look();
    check(value(copy, L"graphics", L"effects") == L"1" && value(copy, L"graphics", L"antialias") == L"<none>",
          "the copy doesn't take it (upstream off)");
    check(settings::pending(), "still pending after a tick");

    // 3. the game writes a key: the file has it and its external edits, the copy has it and none of them; the copy at
    // once, the file a few seconds after the game's last change
    check(ini::set(copy, L"graphics", L"shadows", L"0"), "ini::set on the copy succeeds");
    check(ini::set(copy, L"graphics", L"shadows", L"1 ; a note"), "and again (a slider dragged), with a comment");
    check(value(copy, L"graphics", L"shadows") == L"1", "the copy has it at once, without the comment");
    check(value(file, L"graphics", L"shadows") == L"<none>", "the file doesn't yet");
    check(!settings::pending(), "the game's own change waiting isn't taken for the file's");
    next_look();
    check(value(file, L"graphics", L"shadows") == L"<none>", "a second after, the file still doesn't");
    Sleep(2100);
    settings::tick();
    check(value(file, L"graphics", L"shadows") == L"1", "the key is in the file 3 seconds after the last change, without the comment");
    check(value(file, L"graphics", L"effects") == L"0 ; on by default" && value(file, L"graphics", L"antialias") == L"fxaa",
          "the file keeps the external edits, and its own comments");
    check(value(copy, L"graphics", L"effects") == L"1" && value(copy, L"graphics", L"antialias") == L"<none>",
          "the copy took none of the external edits");
    check(settings::pending(), "still pending");
    check(bom(file) && bom(copy), "UTF-16 byte order marks kept");
    check(ini::set(copy, L"client", L"chat.color", nullptr) && value(copy, L"client", L"chat.color") == L"<none>" && plain(copy),
          "a key removed from the copy is its line taken out");
    ini::save(true);
    check(read_text(file).find(L";chat.color=#112233") != std::wstring::npos, "in vanacore.ini it's commented out where it was");

    // 4. ini.upstream=1 (set on the copy, so also in the file): the next look takes the file
    check(ini::set(copy, L"client", L"ini.upstream", L"1"), "ini.upstream=1 set");
    check(settings::upstream(), "upstream on");
    ini::save(true);
    check(value(file, L"client", L"ini.upstream") == L"1", "ini.upstream=1 is in the file");
    next_look();
    check(value(copy, L"graphics", L"effects") == L"0" && value(copy, L"graphics", L"antialias") == L"fxaa", "taken up");
    check(!settings::pending(), "nothing pending after");
    check(plain(copy), "the copy is still plain");

    // 5. upstream off again; an external write is left; reload() takes it
    check(ini::set(copy, L"client", L"ini.upstream", L"0"), "ini.upstream=0 set");
    check(!settings::upstream(), "upstream off");
    ini::save(true);
    write_utf16(file, L"[client]\r\nini.upstream=0\r\npol=C:\\Games\\POL\r\n\r\n[server]\r\nuser=someone\r\npassword=secret\r\n\r\n"
                      L"[graphics]\r\neffects=2\r\nrenderer=d3d12\r\nantialias=fxaa\r\nshadows=1\r\n");
    next_look();
    check(value(copy, L"graphics", L"effects") == L"0", "an external write isn't taken up (upstream off)");
    check(settings::pending(), "pending");
    check(settings::reload(), "reload succeeds");
    check(value(copy, L"graphics", L"effects") == L"2", "reload took it up");
    check(!settings::pending(), "nothing pending after reload");

    settings::shutdown();
    check(!exists(copy), "shutdown deletes the copy");

    // 6. an account's own file (--ini, the launcher's: made from its profile, plain): the game reads and writes it alone
    const std::wstring mine = base + L"\\vanacore.b26bdff30f24.ini";
    write_utf16(file, L"[graphics]\r\neffects=9\r\nrenderer=d3d11\r\n\r\n[characters]\r\nmain=Player\r\n");
    write_utf16(mine, L"[client]\r\npol=C:\\Games\\POL\r\n\r\n[ffxi]\r\nresolution.game=2560,1440\r\n\r\n"
                      L"[graphics.effects]\r\ndebug=5\r\n\r\n[graphics]\r\ngrass.rings.show=1\r\n");
    const std::wstring copy2 = settings::install(mine, file);
    check(value(copy2, L"graphics.effects", L"debug") == L"<none>" && value(copy2, L"graphics", L"grass.rings.show") == L"<none>",
          "a debug view saved by an older VanaCore isn't in the copy: the game starts without one");
    check(!settings::pending(), "and the file having it isn't a change pending");
    check(ini::set(copy2, L"graphics.effects", L"debug", L"3"), "a debug view picked");
    ini::save(true);
    check(value(copy2, L"graphics.effects", L"debug") == L"3" && value(mine, L"graphics.effects", L"debug") == L"5",
          "the copy has it, the file never gets it");
    check(settings::reload() && value(copy2, L"graphics.effects", L"debug") == L"3", "reload keeps the view up");
    check(ini::set(copy2, L"graphics.effects", L"debug", nullptr), "the view put away");
    check(settings::file() == mine && settings::shared() == file, "the account's file, and vanacore.ini shared");
    check(value(copy2, L"ffxi", L"resolution.game") == L"2560,1440" && value(copy2, L"graphics", L"effects") == L"<none>" &&
              value(copy2, L"graphics", L"renderer") == L"<none>",
          "the copy is the account's file alone: nothing of vanacore.ini's (a missing key is VanaCore's default)");
    check(ini::set(copy2, L"graphics", L"bloom", L"1 ; my note"), "a setting set");
    check(ini::set(copy2, L"ffxi", L"resolution.game", nullptr), "a setting reset");
    ini::save(true);
    check(value(mine, L"graphics", L"bloom") == L"1" && value(mine, L"ffxi", L"resolution.game") == L"<none>",
          "they go to the account's file, without the comment");
    check(read_text(mine).find(L';') == std::wstring::npos, "which keeps no comment");
    check(value(file, L"graphics", L"bloom") == L"<none>" && value(file, L"graphics", L"effects") == L"9",
          "vanacore.ini isn't touched");
    write_utf16(file, L"[graphics]\r\neffects=5\r\n\r\n[characters]\r\nmain=Player\r\n");
    check(!settings::pending(), "a change to vanacore.ini isn't this game's");
    write_utf16(mine, L"[client]\r\npol=C:\\Games\\POL\r\n\r\n[graphics]\r\nbloom=0\r\n");
    check(settings::pending(), "a hand edit of the account's file is pending");
    check(ini::set(copy2, L"client", L"ini.upstream", L"1"), "upstream on");
    ini::save(true); // (the file is looked at once the game's own changes are in it)
    write_utf16(mine, L"[client]\r\npol=C:\\Games\\POL\r\nini.upstream=1\r\n\r\n[graphics]\r\nbloom=0\r\n");
    next_look();
    check(value(copy2, L"graphics", L"bloom") == L"0", "upstream on: the account's file is watched, and taken up");

    // 7. merge(): another game's settings made this one's
    const std::wstring other_game = folder + L"\\vanacore.2147483001.ini";
    write_utf16(other_game, L"[client]\r\npol=D:\\Elsewhere\\POL\r\nchat.color=#445566 ; theirs\r\n\r\n[graphics]\r\neffects=7\r\n"
                            L"grass=1\r\nrenderer=d3d9\r\n\r\n[vana]\r\nx=1\r\n\r\n[mcp]\r\nport=1\r\n");
    check(ini::set(copy2, L"vana", L"x", L"500"), "this window's place is set here");
    check(ini::set(copy2, L"mcp", L"port", L"47800"), "an MCP port is set here");
    const int changed = settings::merge(other_game);
    check(changed >= 3, "merge reports what it changed");
    check(value(copy2, L"graphics", L"effects") == L"7" && value(copy2, L"graphics", L"grass") == L"1" &&
              value(copy2, L"graphics", L"renderer") == L"d3d9",
          "their settings are taken");
    check(value(copy2, L"client", L"chat.color") == L"#445566", "a value's comment isn't");
    check(value(copy2, L"graphics", L"bloom") == L"<none>", "a setting they haven't is gone (its default)");
    check(value(copy2, L"client", L"pol") == L"C:\\Games\\POL" && value(copy2, L"mcp", L"port") == L"47800" &&
              value(copy2, L"vana", L"x") == L"500",
          "the install's path, MCP and the window's place are kept");
    ini::save(true);
    check(value(mine, L"graphics", L"effects") == L"7" && value(mine, L"graphics", L"bloom") == L"<none>", "the file has it too");
    check(settings::merge(other_game) == 0, "a second merge changes nothing");
    check(settings::merge(folder + L"\\no-such-game.ini") == -1, "a game that isn't there is refused");
    DeleteFileW(other_game.c_str());

    // 8. the copy goes with the game; the file stays, with a change still waiting saved
    check(ini::set(copy2, L"graphics", L"bloom", L"1"), "a change made just before the game ends");
    settings::shutdown();
    check(!exists(copy2), "shutdown deletes the copy");
    check(exists(mine), "the file stays");
    check(value(mine, L"graphics", L"bloom") == L"1", "the change waiting is saved as the game ends");
    check(!exists(copy2 + L".writing"), "no .writing file left");

    // cleanup: temp files only
    for (const std::wstring& path : {file, mine, other})
        DeleteFileW(path.c_str());
    RemoveDirectoryW(folder.c_str());
    RemoveDirectoryW(tmp.c_str());
    RemoveDirectoryW(base.c_str());

    // 9. Authentication / TLS 1.3 (SCH_CREDENTIALS v5) & failure classification regressions
    {
        namespace login = vanacore::login;
        check(login::kVersion == login::Version{3, 0, 0}, "default login protocol version matches xiloader 3.0.0");
        check(login::lobby_tls({3, 0, 0}) && !login::lobby_tls({2, 2, 0}), "lobby_tls enabled for 3.x only");
        check(login::profile_relay({2, 2, 0}) && !login::profile_relay({2, 1, 0}), "profile_relay enabled for 2.2+");

        login::Version parsed{};
        check(login::parse_version(L"3.0.0", parsed) && parsed == login::Version{3, 0, 0}, "parse_version accepts 3.0.0");
        check(login::parse_version(L"3.0", parsed) && parsed == login::Version{3, 0, 0}, "parse_version accepts 3.0");
        check(!login::parse_version(L"bad.ver", parsed), "parse_version rejects non-numeric version");

        std::vector<std::pair<std::string, login::Field>> parsed_fields;
        check(login::parse_object(R"({"result":1,"message":"ok"})", parsed_fields) && parsed_fields.size() == 2,
              "parse_object parses flat JSON object");

        // Verify Windows Schannel Credentials13 (dwVersion=5, TLS 1.3 capable) outbound credential acquisition
        CredHandle cred{};
        vanacore::tls::Credentials13 cred13{};
        cred13.dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;
        const SECURITY_STATUS cred_status =
            AcquireCredentialsHandleW(nullptr, const_cast<wchar_t*>(UNISP_NAME_W), SECPKG_CRED_OUTBOUND, nullptr,
                                      &cred13, nullptr, nullptr, &cred, nullptr);
        check(cred13.dwVersion == 5 && cred_status == SEC_E_OK, "Schannel Credentials13 (v5, TLS 1.3) acquired cleanly");
        if (cred_status == SEC_E_OK)
            FreeCredentialsHandle(&cred);

        // Verify DNS failure classification
        std::uint32_t resolved_addr = 0;
        std::wstring dns_err;
        check(!login::resolve(L"nonexistent.invalid.soulspirexi.test", resolved_addr, dns_err) && !dns_err.empty(),
              "DNS failure returns actionable error");

        // Verify TCP connection refused classification on closed loopback port (zero secret leakage)
        const std::wstring secret_pw = L"SuperSecretRegressionPw!99";
        login::Request req{};
        req.command = login::Command::LogIn;
        req.user = L"testuser";
        req.password = secret_pw;
        req.otp = L"123456";
        req.new_password = L"AnotherSecret!88";
        req.trust_token = "trust-token-secret";

        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
        SOCKET temp_sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in closed_addr{};
        closed_addr.sin_family = AF_INET;
        closed_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int addr_len = sizeof(closed_addr);
        std::uint16_t closed_port = 0;
        if (temp_sock != INVALID_SOCKET &&
            ::bind(temp_sock, reinterpret_cast<const sockaddr*>(&closed_addr), sizeof(closed_addr)) == 0 &&
            ::getsockname(temp_sock, reinterpret_cast<sockaddr*>(&closed_addr), &addr_len) == 0) {
            closed_port = ntohs(closed_addr.sin_port);
        }
        if (temp_sock != INVALID_SOCKET)
            closesocket(temp_sock);
        if (closed_port != 0) {
            login::Server closed_server{};
            closed_server.host = L"127.0.0.1";
            closed_server.address = htonl(INADDR_LOOPBACK);
            closed_server.port = closed_port;
            closed_server.timeout_ms = 2000;
            const login::Result tcp_res = login::send(closed_server, req, login::kVersion, true, {});
            check(tcp_res.outcome == login::Outcome::ServerProblem && !tcp_res.message.empty(),
                  "closed loopback port classified as ServerProblem");
            check(tcp_res.message.find(secret_pw) == std::wstring::npos,
                  "TCP error message never leaks password");

            vanacore::tls::Client tls_client;
            std::wstring tls_err;
            check(!tls_client.connect(htonl(INADDR_LOOPBACK), closed_port, L"127.0.0.1", vanacore::tls::Offer::Tls13,
                                      1000, tls_err) && !tls_client.connected() && !tls_err.empty(),
                  "tls::Client::connect fails before connected() on closed port");
        }

        // Verify TLS handshake failure classification against a non-TLS loopback listener
        SOCKET plain_listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in plain_addr{};
        plain_addr.sin_family = AF_INET;
        plain_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int plain_len = sizeof(plain_addr);
        if (plain_listener != INVALID_SOCKET &&
            ::bind(plain_listener, reinterpret_cast<const sockaddr*>(&plain_addr), sizeof(plain_addr)) == 0 &&
            ::listen(plain_listener, 1) == 0 &&
            ::getsockname(plain_listener, reinterpret_cast<sockaddr*>(&plain_addr), &plain_len) == 0) {
            const std::uint16_t plain_port = ntohs(plain_addr.sin_port);
            HANDLE srv = CreateThread(nullptr, 0, &plain_echo_server, reinterpret_cast<void*>(plain_listener), 0, nullptr);
            login::Server plain_server{};
            plain_server.host = L"127.0.0.1";
            plain_server.address = htonl(INADDR_LOOPBACK);
            plain_server.port = plain_port;
            plain_server.timeout_ms = 2000;
            const login::Result tls_res = login::send(plain_server, req, login::kVersion, true, {});
            if (srv != nullptr) {
                WaitForSingleObject(srv, 3000);
                CloseHandle(srv);
            }
            closesocket(plain_listener);
            check(tls_res.outcome == login::Outcome::ServerProblem && !tls_res.message.empty(),
                  "non-TLS server classified as ServerProblem");
            check(tls_res.message.find(secret_pw) == std::wstring::npos,
                  "TLS error message never leaks password");
        } else if (plain_listener != INVALID_SOCKET) {
            closesocket(plain_listener);
        }

        // P0 TLS Security: Application trust callback, loopback fail-closed, downgrade blocking, and lobby verification
        {
            const std::wstring trust_dir = base + L".trust";
            check(CreateDirectoryW(trust_dir.c_str(), nullptr) != FALSE, "isolated trust record directory created");

            vanacore::account::Options opts{};
            opts.dir = trust_dir;
            opts.server.host = L"127.0.0.1";
            opts.server.address = htonl(INADDR_LOOPBACK);
            opts.server.port = 54231;

            check(opts.key_check, "account::Options::key_check defaults to true (fail-closed)");

            const std::string key_a = "SHA256:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=";
            const std::string key_b = "SHA256:BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB=";
            std::wstring trust_msg;

            check(vanacore::trust::judge("", key_a, "", false) == vanacore::trust::Verdict::Remember,
                  "TOFU remembers first presented remote key");
            check(vanacore::trust::judge(key_a, key_b, "", false) == vanacore::trust::Verdict::Changed,
                  "remote server peer-key mismatch returns Changed");
            check(vanacore::trust::judge(key_a, key_b, "", true) == vanacore::trust::Verdict::Changed,
                  "loopback server peer-key mismatch returns Changed (never silent overwrite)");
            check(vanacore::trust::judge(key_a, "", "", true) == vanacore::trust::Verdict::Changed,
                  "empty presented key fails closed even on loopback");
            check(vanacore::trust::judge(key_a, key_b, key_a, true) == vanacore::trust::Verdict::PinMismatch,
                  "pinned key mismatch returns PinMismatch");

            check(vanacore::account::verify_server_key(opts, key_a, trust_msg),
                  "account::verify_server_key records first key on TOFU");
            trust_msg.clear();
            check(!vanacore::account::verify_server_key(opts, key_b, trust_msg) && !trust_msg.empty(),
                  "account::verify_server_key rejects mismatched key on loopback and reports mismatch");
            check(vanacore::trust::known_key(trust_dir, vanacore::trust::server_name(L"127.0.0.1", 54231)) == key_a,
                  "rejected mismatch never overwrites recorded key on loopback");
            trust_msg.clear();
            check(!vanacore::account::verify_server_key(opts, "", trust_msg) && !trust_msg.empty(),
                  "account::verify_server_key rejects empty presented key");
            auto missing_store = opts;
            missing_store.dir += L"\\absent\\profile";
            trust_msg.clear();
            check(!vanacore::account::verify_server_key(missing_store, key_a, trust_msg) && !trust_msg.empty(),
                  "first contact requires a durable key record when no pin is configured");
            missing_store.pinned_key = key_a;
            trust_msg.clear();
            check(vanacore::account::verify_server_key(missing_store, vanacore::trust::normalize(key_a), trust_msg),
                  "explicit matching pin authenticates even when the key store is unavailable");
            trust_msg.clear();
            check(!vanacore::account::verify_server_key(missing_store, vanacore::trust::normalize(key_b), trust_msg) &&
                      !trust_msg.empty(),
                  "unavailable key store never bypasses an explicit pin mismatch");

            check(!login::allow_protocol_negotiation({3, 0, 0}, {2, 0, 1}) &&
                      !login::allow_protocol_negotiation({3, 0, 0}, {2, 2, 0}),
                  "protocol negotiation blocks 3.x TLS lobby downgrade to 2.x plaintext lobby");
            check(login::allow_protocol_negotiation({3, 0, 0}, {3, 1, 0}) &&
                      login::allow_protocol_negotiation({2, 0, 1}, {2, 2, 0}),
                  "same-security protocol negotiation remains permitted");

            check(vanacore::loader::verify_lobby_peer_key(key_a.c_str(), key_a),
                  "loader::verify_lobby_peer_key accepts matching non-empty peer key");
            check(!vanacore::loader::verify_lobby_peer_key(key_a.c_str(), key_b) &&
                      !vanacore::loader::verify_lobby_peer_key(key_a.c_str(), "") &&
                      !vanacore::loader::verify_lobby_peer_key("", key_a) &&
                      !vanacore::loader::verify_lobby_peer_key(nullptr, key_a),
                  "loader::verify_lobby_peer_key fails closed on mismatch or empty key");

            vanacore::GameLogin gl{};
            gl.lobby_tls = 1;
            check(!vanacore::loader::lobby_security_ready(gl),
                  "lobby_security_ready refuses TLS lobby startup without authenticated server_key");
            gl.lobby_tls = 0;
            gl.profile_relay = 1;
            check(!vanacore::loader::lobby_security_ready(gl),
                  "lobby_security_ready refuses PlayOnline relay startup without authenticated server_key");
            std::snprintf(gl.server_key, sizeof(gl.server_key), "%s", key_a.c_str());
            check(vanacore::loader::lobby_security_ready(gl),
                  "lobby_security_ready permits TLS lobby/relay startup with authenticated server_key");

            const std::wstring login_dir = trust_dir + L"\\login";
            DeleteFileW((login_dir + L"\\servers.ini").c_str());
            RemoveDirectoryW(login_dir.c_str());
            RemoveDirectoryW(trust_dir.c_str());
        }

        req.wipe();
        const auto all_zero_w = [](const std::wstring& s) {
            for (wchar_t ch : s)
                if (ch != L'\0')
                    return false;
            return true;
        };
        const auto all_zero_a = [](const std::string& s) {
            for (char ch : s)
                if (ch != '\0')
                    return false;
            return true;
        };
        check(all_zero_w(req.password) && all_zero_w(req.otp) && all_zero_w(req.new_password) &&
                  all_zero_a(req.trust_token),
              "login::Request::wipe scrubs secret credential buffers");
        WSACleanup();
    }

    // ---- SoulspireXI VanaCore-native state & packet engine tests (CLIENT-MODERN-001 Phase A+B) ----
    {
        using namespace vanacore::soulspire;
        EngineState st;
        st.set_enabled(true);

        // 1. Authoritative JSON identity registry loading (Shinobi job=13 branch=1, Berserker job=1 branch=2)
        const char* ident_json = R"({
            "schemaVersion": 1,
            "registryHash": "cf86aa59ff8d16c6",
            "souls": [
                {"jobId": 13, "branchId": 1, "key": "shinobi", "name": "Shinobi", "abbr": "SHN"},
                {"jobId": 1,  "branchId": 2, "key": "berserker", "name": "Berserker", "abbr": "BSK"}
            ]
        })";
        check(st.load_identities_json(ident_json, "unit_test"), "Soulspire loads soul-identities JSON");
        std::string abbr, full;
        check(st.resolve_label(13, 1, false, abbr) && abbr == "SHN", "Shinobi short label resolves to SHN");
        check(st.resolve_label(13, 1, true, full) && full == "Shinobi", "Shinobi full label resolves to Shinobi");
        std::uint8_t j = 0, b = 0;
        check(st.soul_key_to_pair("Shinobi", j, b) && j == 13 && b == 1, "soul_key_to_pair resolves Shinobi -> (13,1)");

        // 2. Binary 0x1FF CRYS & 0x061 job/level packet decoding
        std::uint8_t pkt_61[16]{};
        pkt_61[0x0C] = 13; // NIN
        pkt_61[0x0D] = 75; // Lv.75
        packets::on_incoming(st, 0x061, pkt_61, sizeof(pkt_61), 100);

        std::uint8_t pkt_1ff[16]{};
        std::memcpy(pkt_1ff + 4, "CRYS", 4);
        pkt_1ff[8] = 1;  // ver
        pkt_1ff[9] = 1;  // op
        pkt_1ff[10] = 13; // NIN
        pkt_1ff[11] = 1;  // Shinobi
        const std::uint32_t cid = 424242;
        std::memcpy(pkt_1ff + 12, &cid, 4);
        packets::on_incoming(st, 0x1FF, pkt_1ff, sizeof(pkt_1ff), 200);
        const ActiveSoul active = st.active_soul();
        check(active.known && active.job == 13 && active.branch == 1 && active.effective_level == 75 && active.character_id == cid,
              "0x1FF CRYS + 0x061 activates Shinobi Lv.75");

        // 3. Action catalog + Shadow Squadron: Ni compaction & description formatting
        ActionRecord ss_ni{};
        ss_ni.job = 13;
        ss_ni.branch = 1;
        ss_ni.kind = ActionKind::Spell;
        ss_ni.action_id = 339;
        ss_ni.name = "Shadow Squadron: Ni";
        ss_ni.description = "Summons 3 offensive shadow clones that independently strike your target.";
        check(st.replace_actions({ss_ni}) == 1, "replace_actions stores Shadow Squadron: Ni");
        ActionRecord found{};
        check(st.lookup_action(ActionKind::Spell, 339, found) && found.name == "Shadow Squadron: Ni",
              "lookup_action returns Shadow Squadron: Ni for active Shinobi");
        const std::string row16 = compact_action_row_name("Shadow Squadron: Ni", 16);
        check(row16.size() <= 16 && row16.find(": Ni") != std::string::npos,
              "compact_action_row_name preserves ': Ni' tier suffix within 16 chars");

        // 4. Level-gated visibility at Lv.10/30/50/75 for Spells AND Abilities (preserving unmanaged vanilla fail-open)
        VisibilityRecord vis_ss_ichi{13, 1, ActionKind::Spell, 338, 12, VisibilityRuleAction::Show};
        VisibilityRecord vis_ss_ni{13, 1, ActionKind::Spell, 339, 37, VisibilityRuleAction::Show};
        VisibilityRecord vis_ss_san{13, 1, ActionKind::Spell, 340, 75, VisibilityRuleAction::Show};
        VisibilityRecord vis_ja_lvl30{13, 1, ActionKind::Ability, 610, 30, VisibilityRuleAction::Show};
        VisibilityRecord vis_ja_lvl50{13, 1, ActionKind::Ability, 611, 50, VisibilityRuleAction::Show};
        VisibilityRecord vis_ja_hide{13, 1, ActionKind::Ability, 612, 1, VisibilityRuleAction::Hide};
        check(st.replace_visibility({vis_ss_ichi, vis_ss_ni, vis_ss_san, vis_ja_lvl30, vis_ja_lvl50, vis_ja_hide}) == 6,
              "replace_visibility stores Lv.10/30/50/75 spell & ability rules");

        // Lv.10: all three Shadow Squadron tiers and Lv.30/50 JAs hidden; unmanaged vanilla spells stay Unmanaged (fail-open)
        check(st.decide_visibility(ActionKind::Spell, 338, 10) == VisibilityDecision::Hide, "Shadow Squadron: Ichi hidden at Lv.10");
        check(st.decide_visibility(ActionKind::Spell, 339, 10) == VisibilityDecision::Hide, "Shadow Squadron: Ni hidden at Lv.10");
        check(st.decide_visibility(ActionKind::Ability, 610, 10) == VisibilityDecision::Hide, "Lv.30 ability hidden at Lv.10");
        check(st.decide_visibility(ActionKind::Spell, 320, 10) == VisibilityDecision::Unmanaged, "unmanaged vanilla spell remains fail-open at Lv.10");
        // Lv.30: Ichi & Lv.30 JA unlocked; Ni/San/Lv.50 JA still hidden
        check(st.decide_visibility(ActionKind::Spell, 338, 30) == VisibilityDecision::Show, "Shadow Squadron: Ichi shown at Lv.30");
        check(st.decide_visibility(ActionKind::Spell, 339, 30) == VisibilityDecision::Hide, "Shadow Squadron: Ni hidden at Lv.30");
        check(st.decide_visibility(ActionKind::Ability, 610, 30) == VisibilityDecision::Show, "Lv.30 ability shown at Lv.30");
        check(st.decide_visibility(ActionKind::Ability, 611, 30) == VisibilityDecision::Hide, "Lv.50 ability hidden at Lv.30");
        // Lv.50: Ichi, Ni & Lv.50 JA unlocked; San still hidden
        check(st.decide_visibility(ActionKind::Spell, 339, 50) == VisibilityDecision::Show, "Shadow Squadron: Ni shown at Lv.50");
        check(st.decide_visibility(ActionKind::Spell, 340, 50) == VisibilityDecision::Hide, "Shadow Squadron: San hidden at Lv.50");
        check(st.decide_visibility(ActionKind::Ability, 611, 50) == VisibilityDecision::Show, "Lv.50 ability shown at Lv.50");
        // Lv.75: all unlocked except explicit Hide rule; unmanaged vanilla remains Unmanaged
        check(st.decide_visibility(ActionKind::Spell, 340, 75) == VisibilityDecision::Show, "Shadow Squadron: San shown at Lv.75");
        check(st.decide_visibility(ActionKind::Ability, 612, 75) == VisibilityDecision::Hide, "explicitly hidden ability suppressed at Lv.75");
        check(st.decide_visibility(ActionKind::Ability, 999, 75) == VisibilityDecision::Unmanaged, "unmanaged vanilla ability remains fail-open");

        // 4b. Action search & HelpWind description formatting
        const auto search_hits = st.search_actions("squadron");
        check(search_hits.size() == 1 && search_hits[0].action_id == 339, "search_actions matches case-insensitively");
        const std::string fmt_desc = format_action_description(ss_ni.description, 120);
        check(!fmt_desc.empty() && fmt_desc.size() <= 120, "format_action_description bounds HelpWind length");

        // 5. Weapon rules JSON (Phase D: Berserker DUAL_2H Great Axe + Flintlock appearanceMasks/rangedOnly)
        const char* weap_json = R"({
            "weaponConfigHash": "85de194dbb914f94",
            "rules": [
                {"jobId": 1, "branch": 2, "minEffectiveLevel": 10, "mode": "dual_2h", "mainSkillMask": 64, "subSkillMask": 64}
            ],
            "appearanceMasks": [
                {"jobId": 17, "branch": 1, "hideMain": true, "hideSub": true}
            ],
            "rangedOnly": [
                {"jobId": 17, "branch": 1, "firearmOnly": true, "autoFacing": true}
            ]
        })";
        check(st.load_weapon_config_json(weap_json), "load_weapon_config_json parses Berserker + Flintlock rules");
        st.set_active_soul(cid, 1, 2, 75, true, "unit_test", 250);
        check(st.allows_sub_weapon(6, 18000, 6, 18001), "Berserker Lv.75 allows Dual Great Axe");
        check(st.allows_dual_2h_menu_item(6, 18001), "Berserker Sub-slot picker allows Great Axe");
        check(st.allows_2h_main_with_sub(6, 18000, 6, 18001), "Berserker allows 2H Great Axe Main with Great Axe Sub");
        st.record_local_equipped_weapons(18000, 6, 18001, 6);
        const bool local_remap_ok = st.authorizes_sub_main_namespace(cid, 0x0120u, 255);
        if (!local_remap_ok) {
            const auto a = st.active_soul();
            const auto d = st.diagnostics();
            printf("FAIL: diag enabled=%d cid=%u a.cid=%u job=%u br=%u lv=%u known=%d rules=%u\n",
                   (int)st.enabled(), cid, a.character_id, a.job, a.branch, a.effective_level, (int)a.known, d.weapon_rule_count);
        }
        check(local_remap_ok,
              "Berserker dual Great Axe authorizes PC Sub->Main FTABLE model namespace");
        check(!st.authorizes_sub_main_namespace(cid, 0x0010u, 255) && !st.authorizes_sub_main_namespace(cid, 0x0080u, 255),
              "Vanilla shield model ranges NEVER remap to Main FTABLE namespace");
        check(!st.should_hide_weapon_slot(cid, 6u, 255) && !st.should_hide_weapon_slot(cid, 7u, 255),
              "Berserker melee weapon models are NEVER hidden by Flintlock appearanceMasks");
        // Non-Berserker WAR Souls (Commander branch 1, Spartan branch 3) are strictly denied
        st.set_active_soul(cid, 1, 1, 75, true, "unit_test", 256);
        check(!st.allows_sub_weapon(6, 18000, 6, 18001) && !st.authorizes_sub_main_namespace(cid, 0x0120u, 256),
              "WAR Commander denied Berserker Dual Great Axe & model remap");
        st.set_active_soul(cid, 1, 3, 75, true, "unit_test", 257);
        check(!st.allows_sub_weapon(6, 18000, 6, 18001) && !st.authorizes_sub_main_namespace(cid, 0x0120u, 257),
              "WAR Spartan denied Berserker Dual Great Axe & model remap");
        check(flintlock::source_slot(19221, 0) == 2 && flintlock::source_slot(17257, 1) == 2 &&
              flintlock::source_slot(17343, 2) == 3, "Flintlock offers guns in both hands and bullets in Ranged");
        check(flintlock::source_slot(17216, 0) < 0 && flintlock::source_slot(17336, 2) < 0 &&
              flintlock::source_slot(17343, 1) < 0, "Crossbows, bolts, and bullets in Sub fail the Flintlock filter");
        // Flintlock (COR branch 1) hides Main/Sub melee models and sets rangedOnly; other COR Souls do NOT
        st.set_active_soul(cid, 17, 1, 75, true, "unit_test", 258);
        check(st.is_ranged_only_active() && st.should_hide_weapon_slot(cid, 6u, 258) && st.should_hide_weapon_slot(cid, 7u, 258),
              "Flintlock activates rangedOnly and hides Main/Sub melee weapon models");
        st.set_active_soul(cid, 17, 2, 75, true, "unit_test", 259);
        check(!st.is_ranged_only_active() && !st.should_hide_weapon_slot(cid, 6u, 259) && !st.should_hide_weapon_slot(cid, 7u, 259),
              "COR Gambler does NOT inherit Flintlock rangedOnly or appearanceMasks");
        st.set_active_soul(cid, 17, 3, 75, true, "unit_test", 259);
        check(!st.is_ranged_only_active() && !st.should_hide_weapon_slot(cid, 6u, 259) && !st.should_hide_weapon_slot(cid, 7u, 259),
              "COR Buccaneer does NOT inherit Flintlock rangedOnly or appearanceMasks");
        // Remote peer Berserker via 0x1FC OXSI authorizes remap strictly from peer's own Soul
        std::uint8_t pkt_oxsi[16]{};
        std::memcpy(pkt_oxsi + 4, "OXSI", 4);
        pkt_oxsi[8] = 1;  // ver
        pkt_oxsi[9] = 1;  // WAR
        pkt_oxsi[10] = 2; // Berserker
        pkt_oxsi[11] = 75;
        const std::uint32_t peer_id = 999001u;
        std::memcpy(pkt_oxsi + 12, &peer_id, 4);
        packets::on_incoming(st, 0x1FC, pkt_oxsi, sizeof(pkt_oxsi), 260);
        check(st.authorizes_sub_main_namespace(peer_id, 0x0120u, 265) &&
                  !st.authorizes_sub_main_namespace(peer_id, 84u, 265),
              "Remote peer Berserker OXSI authorizes Sub->Main remap and denies fallback model 84");
        // Production OXSI has two actor identifiers, then job/branch and variable strings.
        std::uint8_t announced[36]{};
        std::memcpy(announced + 4, "OXSI", 4);
        announced[8] = announced[9] = 1;
        std::memcpy(announced + 10, &peer_id, 4);
        std::memcpy(announced + 14, &peer_id, 4);
        announced[18] = 17; announced[19] = 2;
        announced[20] = 4; announced[21] = 7;
        std::memcpy(announced + 22, "PeerGambler", 11);
        packets::on_incoming(st, 0x1fc, announced, sizeof announced, 270);
        check(st.player_menu_branch(peer_id, 17, false, 271) == 2 &&
              st.player_menu_branch(cid, 17, false, 271) == 3 &&
              !st.player_menu_branch(peer_id, 1, false, 271), "Examine resolves the checked actor and main job");
        check(!st.player_menu_branch(peer_id, 17, false, 120271), "Examine expires old nearby announcements");
        announced[9] = announced[19] = announced[21] = 0;
        std::memset(announced + 26, 0, 10);
        packets::on_incoming(st, 0x1fc, announced, 28, 272);
        check(!st.player_menu_branch(peer_id, 17, false, 273), "Examine respects peer removal");
        st.record_search_soul(peer_id, 17, 1);
        check(st.player_menu_branch(peer_id, 17, true, 274) == 1 && st.player_menu_branch(cid, 17, true, 274) == 3,
              "Search keeps same-job players separate");
        st.begin_player_search();
        check(!st.player_menu_branch(peer_id, 17, true, 275), "New search drops previous results");
        st.set_active_soul(cid, 13, 1, 75, true, "unit_test", 260);
        check(!st.allows_sub_weapon(6, 18000, 6, 18001), "Shinobi denied Berserker Dual Great Axe");

        // 6. 0x017 [OXHUD]| and [OXMOB]| parsing + chat suppression (normal chat untouched)
        auto build_017 = [](const char* text) {
            std::vector<std::uint8_t> buf(24 + std::strlen(text) + 1, 0);
            std::memcpy(buf.data() + 23, text, std::strlen(text) + 1);
            return buf;
        };
        const auto p_hud = build_017("[OXHUD]|shinobi|sh=3|shmax=3|feint=1");
        packets::on_incoming(st, 0x017, p_hud.data(), p_hud.size(), 300);
        check(packets::should_suppress_for_game(st, 0x017, p_hud.data(), p_hud.size()), "[OXHUD]| suppressed from stock FFXI chat");
        const HudSnapshot hud = st.hud_snapshot();
        check(hud.soul_key == "shinobi" && hud.kv.at("sh") == "3" && hud.kv.at("feint") == "1",
              "[OXHUD]| parsed Shinobi shadows=3 and feint=1");

        const auto p_mob = build_017("[OXMOB]|17199452|1|1|");
        packets::on_incoming(st, 0x017, p_mob.data(), p_mob.size(), 310);
        check(packets::should_suppress_for_game(st, 0x017, p_mob.data(), p_mob.size()), "[OXMOB]| suppressed from stock FFXI chat");
        MobStatusSnapshot mob{};
        check(st.mob_status(17199452u, mob) && mob.payload == "1|1|", "[OXMOB]| tracked mob 17199452");

        const auto p_normal = build_017("Hello Qufim Island!");
        packets::on_incoming(st, 0x017, p_normal.data(), p_normal.size(), 320);
        check(!packets::should_suppress_for_game(st, 0x017, p_normal.data(), p_normal.size()),
              "ordinary player chat is NEVER suppressed");

        // 6b. 0x1FC OXHD (binary unlocked/job/soul_key), 64-byte 0x1FF CRYS, 0x1FD OXTL, 0x1FE OXKE
        {
            std::vector<std::uint8_t> pkt_oxhd(16 + 9, 0);
            std::memcpy(pkt_oxhd.data() + 4, "OXHD", 4);
            pkt_oxhd[8] = 1;  // ver
            pkt_oxhd[9] = 1;  // unlocked=true (must NOT be misread as job=1)
            pkt_oxhd[10] = 1; // job_id=1 WAR (must NOT be misread as branch=1 Commander!)
            pkt_oxhd[11] = 9; // key_len="berserker"
            std::memcpy(pkt_oxhd.data() + 16, "berserker", 9);
            packets::on_incoming(st, 0x1FC, pkt_oxhd.data(), pkt_oxhd.size(), 322);
            const ActiveSoul after_oxhd = st.active_soul();
            check(after_oxhd.known && after_oxhd.job == 1 && after_oxhd.branch == 2,
                  "binary 0x1FC OXHD decodes berserker -> WAR branch 2 (not Commander branch 1)");

            std::uint8_t pkt_crys64[64]{};
            pkt_crys64[0] = 0xFF; pkt_crys64[1] = 0x21;
            std::memcpy(pkt_crys64 + 4, "CRYS", 4);
            pkt_crys64[8] = 1;  // ver
            pkt_crys64[9] = 0;  // result=ok
            pkt_crys64[10] = 0x01; pkt_crys64[11] = 0x40; // request_id=0x4001
            pkt_crys64[12] = 1; // WAR
            pkt_crys64[13] = 24;
            pkt_crys64[14] = 75;
            pkt_crys64[16 + 1 * 2] = 0x0E; // owned_mask
            pkt_crys64[16 + 1 * 2 + 1] = 2; // active=Berserker
            packets::on_incoming(st, 0x1FF, pkt_crys64, sizeof(pkt_crys64), 323);
            const ActiveSoul after_crys64 = st.active_soul();
            check(after_crys64.known && after_crys64.job == 1 && after_crys64.branch == 2 && after_crys64.effective_level == 75,
                  "64-byte 0x1FF CRYS decodes WAR Lv.75 Berserker cleanly");
        }
        std::uint8_t pkt_1fd[12]{};
        std::memcpy(pkt_1fd + 4, "OXTL", 4);
        packets::on_incoming(st, 0x1FD, pkt_1fd, sizeof(pkt_1fd), 325);
        std::uint8_t pkt_1fe[12]{};
        std::memcpy(pkt_1fe + 4, "OXKE", 4);
        packets::on_incoming(st, 0x1FE, pkt_1fe, sizeof(pkt_1fe), 326);
        const auto p_tal = build_017("[OXTAL]|META|NIN|75|5|0|5|9|0|Shinobi");
        packets::on_incoming(st, 0x017, p_tal.data(), p_tal.size(), 327);
        check(packets::should_suppress_for_game(st, 0x017, p_tal.data(), p_tal.size()), "[OXTAL]| suppressed from chat");

        // 6c. BRAND-001 canonical Soulspire protocol frames (SSHD, SSSI, SSTL, SSKE, [SSHUD]|, [SSMOB]|, [SSTAL]|, [SSBST]|)
        {
            std::vector<std::uint8_t> pkt_sshd(16 + 9, 0);
            std::memcpy(pkt_sshd.data() + 4, "SSHD", 4);
            pkt_sshd[8] = 1;
            pkt_sshd[9] = 1;
            pkt_sshd[10] = 1;
            pkt_sshd[11] = 9;
            std::memcpy(pkt_sshd.data() + 16, "berserker", 9);
            packets::on_incoming(st, 0x1FC, pkt_sshd.data(), pkt_sshd.size(), 328);
            const ActiveSoul after_sshd = st.active_soul();
            check(after_sshd.known && after_sshd.job == 1 && after_sshd.branch == 2,
                  "canonical 0x1FC SSHD decodes berserker -> WAR branch 2");

            std::uint8_t pkt_sssi[16]{};
            std::memcpy(pkt_sssi + 4, "SSSI", 4);
            pkt_sssi[8] = 1;
            pkt_sssi[9] = 1;
            pkt_sssi[10] = 2;
            pkt_sssi[11] = 75;
            const std::uint32_t peer2 = 999002u;
            std::memcpy(pkt_sssi + 12, &peer2, 4);
            packets::on_incoming(st, 0x1FC, pkt_sssi, sizeof(pkt_sssi), 329);
            check(st.authorizes_sub_main_namespace(peer2, 0x0120u, 330),
                  "canonical 0x1FC SSSI authorizes peer Berserker remap");

            std::uint8_t pkt_sstl[12]{};
            std::memcpy(pkt_sstl + 4, "SSTL", 4);
            packets::on_incoming(st, 0x1FD, pkt_sstl, sizeof(pkt_sstl), 331);
            std::uint8_t pkt_sske[12]{};
            std::memcpy(pkt_sske + 4, "SSKE", 4);
            packets::on_incoming(st, 0x1FE, pkt_sske, sizeof(pkt_sske), 332);

            const auto p_sshud = build_017("[SSHUD]|shinobi|sh=2|shmax=3");
            const auto p_ssmob = build_017("[SSMOB]|17199453|1|1|");
            const auto p_sstal = build_017("[SSTAL]|META|WAR|75|5|0|5|6|0|Berserker");
            const auto p_ssbst = build_017("[SSBST]|1|3|5|30");
            packets::on_incoming(st, 0x017, p_sshud.data(), p_sshud.size(), 333);
            packets::on_incoming(st, 0x017, p_ssmob.data(), p_ssmob.size(), 334);
            packets::on_incoming(st, 0x017, p_sstal.data(), p_sstal.size(), 335);
            packets::on_incoming(st, 0x017, p_ssbst.data(), p_ssbst.size(), 336);
            check(packets::should_suppress_for_game(st, 0x017, p_sshud.data(), p_sshud.size()) &&
                      packets::should_suppress_for_game(st, 0x017, p_ssmob.data(), p_ssmob.size()) &&
                      packets::should_suppress_for_game(st, 0x017, p_sstal.data(), p_sstal.size()) &&
                      packets::should_suppress_for_game(st, 0x017, p_ssbst.data(), p_ssbst.size()),
                  "canonical [SSHUD]/[SSMOB]/[SSTAL]/[SSBST] frames are all suppressed from stock FFXI chat");
        }
        st.set_hook_statuses({
            {"packet_lifecycle", "packets", "vanacore_shared", "replaced", 0, true, 1, "ok"},
            {"ability_list_filter", "visibility", "soulspire", "migrated", 0x22562Fu, true, 2, "installed"},
        }, kCapVanaCoreNative | kCapAbilityVisibility);
        const DiagnosticsSnapshot diag = st.diagnostics();
        check(diag.packets_1fd == 2 && diag.packets_1fe == 2 && diag.packets_oxtal == 2 &&
              diag.hooks_installed == 2 && diag.hooks_total == 2 &&
              diag.hooks[1].disposition == "migrated" && (diag.capabilities & kCapAbilityVisibility) != 0 &&
              st.all_mob_statuses().size() == 2,
              "Phase B.2 + BRAND-001 diagnostics report canonical and compat packet counts, Hook #20 capability, and mob statuses");

        // 6c. Native Commands menu (Status -> Soulspire -> Equipment) & open_core queue
        st.request_open_core();
        check(st.consume_open_core() == 1 && st.consume_open_core() == 0,
              "request_open_core / consume_open_core atomically delivers menu activation");

        // 7. Zone transition clears stale session state cleanly & releases UI input ownership
        InputOwnershipState& io = input_ownership();
        io.release_all("test_reset", 350);
        const UiInputTransition acq = io.acquire("soulspire_core", {true, true, true, 1500}, 360);
        check(acq.became_active && acq.active && acq.block_mouse && acq.capture_gamepad && acq.show_cursor,
              "acquire_ui_input transitions Gameplay -> UiActive with cursor visible");
        check(io.wants_visible_cursor() && io.snapshot().owner_count == 1,
              "active UI input owner requests single visible cursor");

        std::uint8_t pkt_00b[8]{};
        packets::on_incoming(st, 0x00B, pkt_00b, sizeof(pkt_00b), 400);
        check(!st.active_soul().known && st.tracked_mob_count() == 0, "0x00B zone-out resets stale Soul and mob state");
        check(!io.active() && !io.wants_visible_cursor() && io.snapshot().last_release_reason == "zone_out",
              "0x00B zone-out releases UI input ownership and restores gameplay cursor");

        // 8. Focus loss (Alt-Tab) and lease expiry auto-release UI input ownership
        io.acquire("soulspire_core", {true, true, true, 1000}, 500);
        const UiInputTransition bg = io.tick(550, true);
        check(bg.became_inactive && !bg.active && io.snapshot().last_release_reason == "focus_loss",
              "window focus loss (Alt-Tab) automatically releases UI input ownership");

        io.acquire("soulspire_core", {true, true, true, 500}, 600);
        const UiInputTransition exp = io.tick(1200, false);
        check(exp.became_inactive && !exp.active && io.snapshot().last_release_reason == "lease_expired",
              "expired UI input lease automatically restores gameplay ownership");

        // 9. Repeated open/close cycles keep acquire/release counts balanced with zero drift
        const auto before = io.snapshot();
        for (int cycle = 0; cycle < 10; ++cycle) {
            const auto t_base = static_cast<std::uint64_t>(2000 + cycle * 100);
            const auto open_tr = io.acquire("soulspire_core", {true, true, true, 1500}, t_base);
            const auto close_tr = io.release("soulspire_core", "closed", t_base + 50);
            check(open_tr.became_active && close_tr.became_inactive && !io.active(),
                  "repeated open/close cycle acquires and restores cleanly");
        }
        const auto after = io.snapshot();
        check(after.acquire_count == before.acquire_count + 10 && after.release_count == before.release_count + 10,
              "10 repeated open/close cycles have balanced acquire/release counts");
    }

    // 10. Retail PlayOnline Interface registry policy & silent pre-D3D GameStart exit regressions
    {
        namespace policy = vanacore::registry::policy;

        // Direct HKLM, WOW6432Node, kernel path, trailing slash, and stand-in-relative paths all resolve to real HKLM Interface
        check(policy::real_interface_subkey(L"HKLM\\SOFTWARE\\PlayOnlineUS\\Interface") ==
                  std::optional<std::wstring>(L"SOFTWARE\\PlayOnlineUS\\Interface"),
              "HKLM PlayOnlineUS\\Interface resolves to real HKLM subkey");
        check(policy::real_interface_subkey(L"HKLM\\SOFTWARE\\WOW6432Node\\PlayOnlineUS\\Interface") ==
                  std::optional<std::wstring>(L"SOFTWARE\\PlayOnlineUS\\Interface"),
              "HKLM WOW6432Node PlayOnlineUS\\Interface resolves to real HKLM subkey");
        check(policy::real_interface_subkey(L"\\REGISTRY\\MACHINE\\SOFTWARE\\WOW6432Node\\PlayOnlineEU\\Interface\\") ==
                  std::optional<std::wstring>(L"SOFTWARE\\PlayOnlineEU\\Interface"),
              "kernel-form PlayOnlineEU\\Interface with trailing slash resolves to real HKLM subkey");
        check(policy::real_interface_subkey(L"\\REGISTRY\\MACHINE\\SOFTWARE\\PlayOnline\\Interface") ==
                  std::optional<std::wstring>(L"SOFTWARE\\PlayOnline\\Interface"),
              "JP PlayOnline\\Interface resolves to real HKLM subkey");
        check(policy::real_interface_subkey(
                  L"\\REGISTRY\\USER\\S-1-5-21-1000\\Software\\VanaCore\\Registry\\PlayOnlineUS\\Interface") ==
                  std::optional<std::wstring>(L"SOFTWARE\\PlayOnlineUS\\Interface"),
              "stand-in-relative PlayOnlineUS\\Interface resolves to real HKLM subkey (not empty HKCU stand-in)");
        check(policy::real_interface_subkey(L"HKCU\\Software\\VanaCore\\Registry\\PlayOnlineUS\\interface") ==
                  std::optional<std::wstring>(L"SOFTWARE\\PlayOnlineUS\\Interface"),
              "case-insensitive stand-in Interface resolves to real HKLM subkey");

        // Non-Interface PlayOnline keys remain stand-ins; unrelated Interface keys are never intercepted
        check(!policy::real_interface_subkey(L"HKLM\\SOFTWARE\\PlayOnlineUS\\InstallFolder").has_value(),
              "InstallFolder stays on stand-in/served path");
        check(!policy::real_interface_subkey(L"HKLM\\SOFTWARE\\PlayOnlineUS\\SquareEnix\\FinalFantasyXI").has_value(),
              "FinalFantasyXI settings key stays on stand-in path");
        check(!policy::real_interface_subkey(L"HKLM\\SOFTWARE\\PlayOnline\\SQUARE\\FinalFantasyXI").has_value(),
              "JP SQUARE\\FinalFantasyXI settings key stays on stand-in path");
        check(!policy::real_interface_subkey(L"HKLM\\SOFTWARE\\PlayOnlineUS\\Product").has_value(),
              "Product key stays on stand-in path");
        check(!policy::real_interface_subkey(L"HKLM\\SOFTWARE\\PlayOnlineUS").has_value(),
              "PlayOnlineUS root key stays on stand-in path");
        check(!policy::real_interface_subkey(L"HKCR\\Interface").has_value(),
              "unrelated HKCR\\Interface is never redirected");
        check(!policy::real_interface_subkey(L"HKCU\\Software\\OtherApp\\Interface").has_value(),
              "unrelated HKCU app Interface key is never redirected");

        // Relative "Interface" subkey detection
        check(policy::is_interface_subkey("Interface") && policy::is_interface_subkey("interface") &&
                  policy::is_interface_subkey("\\Interface\\"),
              "is_interface_subkey matches Interface regardless of case or surrounding slashes");
        check(!policy::is_interface_subkey(nullptr) && !policy::is_interface_subkey("") &&
                  !policy::is_interface_subkey("InstallFolder") && !policy::is_interface_subkey("Interface\\Sub"),
              "is_interface_subkey rejects null, empty, sibling, and nested subkeys");

        // Real HKLM Interface opens are strictly read-only and default to 32-bit WOW64 view
        // Note: KEY_READ and KEY_WRITE both include READ_CONTROL (STANDARD_RIGHTS_READ == STANDARD_RIGHTS_WRITE),
        // so verify no mutating registry access bits remain.
        constexpr REGSAM kMutatingBits = KEY_SET_VALUE | KEY_CREATE_SUB_KEY | DELETE | WRITE_DAC | WRITE_OWNER;
        const REGSAM stripped_all = policy::interface_read_only_access(KEY_ALL_ACCESS);
        check(stripped_all == (KEY_READ | KEY_WOW64_32KEY) && (stripped_all & kMutatingBits) == 0,
              "interface_read_only_access strips KEY_ALL_ACCESS to KEY_READ|KEY_WOW64_32KEY");
        const REGSAM kept_64 = policy::interface_read_only_access(KEY_WRITE | KEY_WOW64_64KEY);
        check(kept_64 == (KEY_READ | KEY_WOW64_64KEY) && (kept_64 & kMutatingBits) == 0,
              "interface_read_only_access strips write rights while preserving explicit KEY_WOW64_64KEY");

        // Silent pre-Direct3D GameStart return (S_OK / 0x00000000) is classified as startup failure
        const auto silent_pre_d3d =
            vanacore::loader::classify_game_start_exit(S_OK, false, vanacore::kExitGameStartFailed);
        check(silent_pre_d3d.outcome == vanacore::loader::GameStartOutcome::ExitedBeforeDirect3D &&
                  silent_pre_d3d.exit_code == vanacore::kExitGameStartFailed && silent_pre_d3d.exit_code != 0,
              "GameStart S_OK before Direct3DCreate8 classifies as ExitedBeforeDirect3D with non-zero exit");
        const auto err_pre_d3d =
            vanacore::loader::classify_game_start_exit(E_FAIL, false, vanacore::kExitGameStartFailed);
        check(err_pre_d3d.outcome == vanacore::loader::GameStartOutcome::ExitedBeforeDirect3D &&
                  err_pre_d3d.exit_code == vanacore::kExitGameStartFailed,
              "GameStart failure HRESULT before Direct3DCreate8 classifies as ExitedBeforeDirect3D");
        const auto clean_exit =
            vanacore::loader::classify_game_start_exit(S_OK, true, vanacore::kExitGameStartFailed);
        check(clean_exit.outcome == vanacore::loader::GameStartOutcome::CleanExit && clean_exit.exit_code == 0,
              "GameStart return after Direct3DCreate8 classifies as CleanExit (exit 0)");

        // PLAYER-CMD-001: Verify [mcp] available and [developer] enabled default to 0 (fail-closed)
        CreateDirectoryW(base.c_str(), nullptr);
        const std::wstring default_ini = base + L"\\player_default.ini";
        write_utf16(default_ini, L"[server]\r\nserver=play.soulspirexi.com\r\n");
        check(GetPrivateProfileIntW(L"mcp", L"available", 0, default_ini.c_str()) == 0,
              "MCP [mcp] available defaults to 0 when omitted");
        check(GetPrivateProfileIntW(L"developer", L"enabled", 0, default_ini.c_str()) == 0,
              "Developer [developer] enabled defaults to 0 when omitted");
        const std::wstring optin_ini = base + L"\\dev_optin.ini";
        write_utf16(optin_ini, L"[mcp]\r\navailable=1\r\n[developer]\r\nenabled=1\r\n");
        check(GetPrivateProfileIntW(L"mcp", L"available", 0, optin_ini.c_str()) == 1,
              "MCP [mcp] available honors explicit available=1 opt-in");
        check(GetPrivateProfileIntW(L"developer", L"enabled", 0, optin_ini.c_str()) == 1,
              "Developer [developer] enabled honors explicit enabled=1 opt-in");
        DeleteFileW(default_ini.c_str());
        DeleteFileW(optin_ini.c_str());

        // CLIENT-ADDON-001: Verify [soulspire] enabled defaults to 1 (protected core active) and honors 0 (baseline)
        const std::wstring ss_default_ini = base + L"\\ss_default.ini";
        write_utf16(ss_default_ini, L"[server]\r\nserver=play.soulspirexi.com\r\n");
        check(GetPrivateProfileIntW(L"soulspire", L"enabled", 1, ss_default_ini.c_str()) == 1,
              "Soulspire [soulspire] enabled defaults to 1 when omitted");
        const std::wstring ss_baseline_ini = base + L"\\ss_baseline.ini";
        write_utf16(ss_baseline_ini, L"[soulspire]\r\nenabled=0\r\n");
        check(GetPrivateProfileIntW(L"soulspire", L"enabled", 1, ss_baseline_ini.c_str()) == 0,
              "Soulspire [soulspire] enabled=0 disables protected core enforcement in baseline profile");
        DeleteFileW(ss_default_ini.c_str());
        DeleteFileW(ss_baseline_ini.c_str());
        RemoveDirectoryW(base.c_str());
    }

    // QA-SOUL-COMPANIONS-001: VanaCore-native Soul Echoes Magic visibility, naming & button rebranding tests
    {
        using namespace vanacore::soulspire;
        EngineState st;
        st.set_enabled(true);
        const char* sample_json = R"json({
            "companionHash": "test1234",
            "systemName": "Soul Echoes",
            "categoryLabel": "Echoes",
            "companions": [
                {"spellId": 896, "soulId": "war_support", "displayName": "Commander", "description": "WAR Commander (SUPPORT)"},
                {"spellId": 897, "soulId": "war_dps", "displayName": "Berserker", "description": "WAR Berserker (DPS)"}
            ]
        })json";
        check(st.load_companions_json(sample_json), "load_companions_json parses canonical Soul Echoes JSON");
        check(st.companion_category_label() == "Echoes",
              "companion_category_label returns canonical Echoes short UI label");
        check(st.companion_system_name() == "Soul Echoes",
              "companion_system_name returns canonical Soul Echoes system name");
        check(st.companion_spell_count() == 2, "companion_spell_count reports loaded Soul Echo spells");
        check(!st.companions_enabled(), "companions_enabled defaults to false (fail-closed)");
        check(st.decide_visibility(ActionKind::Spell, 897) == VisibilityDecision::Hide,
              "unauthorized client hides Soul Echo spell 897");
        check(st.decide_visibility(ActionKind::Spell, 980) == VisibilityDecision::Hide,
              "legacy Trust spell 980 is always hidden");

        ActionRecord rec{};
        check(!st.lookup_action(ActionKind::Spell, 897, rec),
              "lookup_action refuses Soul Echo spell name when unauthorized");

        check(st.observe_sscmp_frame("enabled=1|hash=test1234"), "observe_sscmp_frame parses enabled=1");
        check(st.companions_enabled(), "companions_enabled becomes true after server frame");
        check(st.decide_visibility(ActionKind::Spell, 897) == VisibilityDecision::Show,
              "authorized tester sees Soul Echo spell 897");
        check(st.decide_visibility(ActionKind::Spell, 980) == VisibilityDecision::Hide,
              "legacy Trust spell 980 remains hidden even when authorized");
        check(st.lookup_action(ActionKind::Spell, 897, rec) && rec.name == "Berserker",
              "lookup_action returns canonical Soul name Berserker for spell 897");

        // Soul Echoes text rebranding rules & player-chat safety
        check(rebrand_echoes_text("Trust") == "Echoes", "standalone Trust rebrands to Echoes");
        check(rebrand_echoes_text("You cannot use Trust magic at this time.") ==
                  "You cannot use Soul Echoes at this time.",
              "Trust magic system message rebrands to Soul Echoes");
        check(rebrand_echoes_text("You cannot call forth alter egos here.") ==
                  "You cannot call forth Soul Echoes here.",
              "alter egos system message rebrands to Soul Echoes");
        check(rebrand_echoes_text("Dismiss an alter ego.") == "Dismiss a Soul Echo.",
              "an alter ego rebrands cleanly to a Soul Echo");
        check(rebrand_echoes_text("Soul Companions enabled for Soul Companion testing.") ==
                  "Soul Echoes enabled for Soul Echo testing.",
              "Soul Companion(s) strings rebrand to Soul Echo(es)");
        check(rebrand_echoes_text("We entrust this trusted item without distrust.") ==
                  "We entrust this trusted item without distrust.",
              "unrelated words containing trust substring remain untouched");
        check(rebrand_echoes_text("He trusts you with your trust and the trust of the realm.") ==
                  "He trusts you with your trust and the trust of the realm.",
              "lowercase English trust/trusts in dialogue remain untouched");
        check(rebrand_echoes_text("\x1E\x43Trust magic\x1E\x01 cannot be used while having gained enmity.") ==
                  "\x1E\x43Soul Echoes\x1E\x01 cannot be used while having gained enmity.",
              "FFXI alphanumeric color-code prefix 0x1E 0x43 does not block Trust magic rebranding");
        check(rebrand_echoes_text("You have called forth your maximum number of \x1E\x31" "alter egos\x1E\x01.") ==
                  "You have called forth your maximum number of \x1E\x31Soul Echoes\x1E\x01.",
              "FFXI alphanumeric color-code prefix 0x1E 0x31 does not block alter egos rebranding");
        check(rebrand_echoes_text("\x1F\x79Trust\x1E\x01: Commander joins the party.") ==
                  "\x1F\x79Soul Echoes\x1E\x01: Commander joins the party.",
              "FFXI 0x1F alphanumeric color-code prefix does not block standalone Trust rebranding");
        check(rebrand_echoes_text("Trust: Commander joins the party.") == "Echo: Commander joins the party.",
              "Trust: prefix rebrands cleanly to Echo: while preserving Echo character name");
        check(rebrand_echoes_text("An alter ego has joined your party.") == "A Soul Echo has joined your party.",
              "sentence-initial An alter ego preserves capitalization");
        check(rebrand_echoes_text("Your Trust was defeated by Goblin.") == "Your Soul Echo was defeated by Goblin.",
              "singular Your Trust rebrands cleanly to Your Soul Echo");
        check(rebrand_echoes_text("Trust's HP fell to 0.") == "Soul Echo's HP fell to 0.",
              "possessive Trust's rebrands cleanly to Soul Echo's");
        check(rebrand_echoes_text("Commander hits Goblin for 120 points of damage.") ==
                  "Commander hits Goblin for 120 points of damage.",
              "Echo character names in combat log messages are preserved verbatim");
        check(!is_system_rebrand_chat_mode(1) && !is_system_rebrand_chat_mode(3) &&
                  !is_system_rebrand_chat_mode(5) && !is_system_rebrand_chat_mode(12) &&
                  !is_system_rebrand_chat_mode(211) && !is_system_rebrand_chat_mode(212) &&
                  !is_system_rebrand_chat_mode(217) && !is_system_rebrand_chat_mode(219),
              "player chat channels (Say/Shout/Yell/Tell/Party/LS/LS2/Unity/Assist) are never rebranded");
        check(is_system_rebrand_chat_mode(26) && is_system_rebrand_chat_mode(27) &&
                  is_system_rebrand_chat_mode(28) && is_system_rebrand_chat_mode(121) &&
                  is_system_rebrand_chat_mode(206),
              "combat/battle (26/27/28) and system (121/206) message channels are eligible for Soul Echoes rebranding");

        // Native FFXI CYySprite button decode, zero-clipping fit & synthesis round-trip (88x16 pill)
        const int echoes_px = measure_font_text_px("Echoes");
        check(echoes_px == 54 && echoes_px <= 88 - 8,
              "Echoes short label (54px) fits 88px native button pill with >= 8px margin");
        std::string fitted;
        check(choose_fitted_echoes_button_label("Trust", 88, fitted) && fitted == "Echoes",
              "88px Trust button maps to Echoes");
        check(choose_fitted_echoes_button_label("Trust Magic", 88, fitted) && fitted == "Echoes",
              "88px Trust Magic button safely falls back to Echoes without clipping");
        check(choose_fitted_echoes_button_label("Trust Magic", 120, fitted) && fitted == "Soul Echoes",
              "120px Trust Magic button uses full Soul Echoes label");
        check(choose_fitted_echoes_button_label("Release Trust", 88, fitted) && fitted == "Dismiss",
              "88px Release Trust button fits Dismiss without clipping");
        check(!choose_fitted_echoes_button_label("White Magic", 88, fitted),
              "unrelated White Magic button is left untouched");

        // Synthetic 88x16 "Trust" CYySprite round-trip (including 512x512 HD UV scale verification)
        EchoesMenuSpriteBank src_shape{};
        const char* trust_word = "Trust";
        const std::size_t trust_len = 5u;
        const std::size_t src_total = 2u + trust_len * 2u;
        const std::int16_t pill_x0[2] = {0, 48};
        const std::int16_t pill_x1[2] = {48, 88};
        for (std::size_t p = 0; p < 2u; ++p) {
            std::memcpy(src_shape.tiles[p] + 0x32, "menu    buttonto", 16);
            const std::int16_t xs[4] = {pill_x0[p], pill_x1[p], pill_x0[p], pill_x1[p]};
            const std::int16_t ys[4] = {0, 0, 16, 16};
            std::memcpy(src_shape.tiles[p] + 0xC0, xs, sizeof(xs));
            std::memcpy(src_shape.tiles[p] + 0xC8, ys, sizeof(ys));
        }
        const float hd_inv = 1.0f / 512.0f;
        int cur_x = 5;
        for (std::size_t i = 0; i < trust_len; ++i) {
            const EchoesFontGlyph* g = find_echoes_glyph_by_char(trust_word[i]);
            check(g != nullptr, "Trust glyph exists in font table");
            if (g == nullptr) break;
            const std::size_t sh_i = 2u + i;
            const std::size_t fg_i = 2u + trust_len + i;
            std::memcpy(src_shape.tiles[sh_i] + 0x32, "font    font    ", 16);
            src_shape.tiles[sh_i][0x2E] = 2u;
            std::memcpy(src_shape.tiles[fg_i] + 0x32, "font    font    ", 16);
            src_shape.tiles[fg_i][0x2E] = 0u;
            const int y0 = 12 - (static_cast<int>(g->row) + 10 - static_cast<int>(g->v));
            patch_echoes_letter_quad(src_shape.tiles[sh_i], src_shape.tiles[sh_i], *g, cur_x + 2, y0 + 2, hd_inv, hd_inv);
            patch_echoes_letter_quad(src_shape.tiles[fg_i], src_shape.tiles[fg_i], *g, cur_x, y0, hd_inv, hd_inv);
            cur_x += static_cast<int>(g->w);
        }
        for (std::size_t i = 0; i < src_total; ++i) {
            std::uint8_t* next_p = (i + 1u < src_total) ? src_shape.nodes[i + 1u] : nullptr;
            std::uint8_t* tile_p = src_shape.tiles[i];
            std::memcpy(src_shape.nodes[i] + 0x00, &next_p, sizeof(next_p));
            std::memcpy(src_shape.nodes[i] + 0x10, &tile_p, sizeof(tile_p));
            src_shape.nodes[i][0x14] = 0u;
        }
        std::uint8_t* head_p = src_shape.nodes[0];
        const std::uint32_t cnt = static_cast<std::uint32_t>(src_total);
        std::memcpy(src_shape.sprite + 0x04, &head_p, sizeof(head_p));
        std::memcpy(src_shape.sprite + 0x14, &cnt, sizeof(cnt));

        DecodedButtonSprite dec_src{};
        check(decode_button_sprite_label(src_shape.sprite, dec_src) && dec_src.label_view() == "Trust" &&
                  dec_src.pill_left == 0 && dec_src.pill_right == 88,
              "decode_button_sprite_label decodes synthetic 88px Trust button");

        EchoesMenuSpriteBank out_bank{};
        check(synthesize_echoes_button_sprite(out_bank, src_shape.sprite, dec_src, "Echoes"),
              "synthesize_echoes_button_sprite builds Echoes CYySprite");

        DecodedButtonSprite dec_out{};
        check(decode_button_sprite_label(out_bank.sprite, dec_out) && dec_out.label_view() == "Echoes" &&
                  dec_out.pill_left == 0 && dec_out.pill_right == 88,
              "synthesized button decodes cleanly back to Echoes within 88px pill");

        // Verify HD 512x512 UV scale was preserved on synthesized 'E' foreground quad (tile index 2 + 6 = 8)
        float u0_e = 0.0f, u1_e = 0.0f;
        std::memcpy(&u0_e, out_bank.tiles[8] + 0x50 + 0 * 0x1C + 0x14, sizeof(float));
        std::memcpy(&u1_e, out_bank.tiles[8] + 0x50 + 1 * 0x1C + 0x14, sizeof(float));
        const float expected_du = 9.0f * hd_inv;
        check((u1_e - u0_e) > expected_du - 0.0005f && (u1_e - u0_e) < expected_du + 0.0005f,
              "synthesized button preserves dynamic HD font sheet UV scale");

        st.reset_session();
        check(!st.companions_enabled(), "reset_session resets companions_enabled to false (fail-closed)");
        check(st.decide_visibility(ActionKind::Spell, 897) == VisibilityDecision::Hide,
              "Soul Echo spell 897 hidden again after session reset");
        // Regression test: retail Trust spells 1018 (Iroha II), 1019 (Shantotto II), and 1020..1023 must ALWAYS be hidden
        check(st.decide_visibility(ActionKind::Spell, 1018) == VisibilityDecision::Hide,
              "retail Trust spell 1018 (Iroha II) hidden when Echoes disabled");
        check(st.decide_visibility(ActionKind::Spell, 1019) == VisibilityDecision::Hide,
              "retail Trust spell 1019 (Shantotto II) hidden when Echoes disabled");
        check(st.decide_visibility(ActionKind::Spell, 1023) == VisibilityDecision::Hide,
              "retail Trust ceiling spell 1023 hidden when Echoes disabled");
        st.set_companions_enabled(true);
        check(st.decide_visibility(ActionKind::Spell, 1018) == VisibilityDecision::Hide,
              "retail Trust spell 1018 (Iroha II) permanently hidden even when Echoes enabled");
        check(st.decide_visibility(ActionKind::Spell, 1019) == VisibilityDecision::Hide,
              "retail Trust spell 1019 (Shantotto II) permanently hidden even when Echoes enabled");
        check(st.decide_visibility(ActionKind::Spell, 1023) == VisibilityDecision::Hide,
              "retail Trust ceiling spell 1023 permanently hidden even when Echoes enabled");
        ActionRecord trust_leak{};
        check(!st.lookup_action(ActionKind::Spell, 1018, trust_leak) &&
                  !st.lookup_action(ActionKind::Spell, 1019, trust_leak),
              "lookup_action never returns metadata for legacy Trust spells 1018/1019");
        // Verify dynamic role icon resolution (iconId / iconIdV2) for Soul Echoes via hook_magic_icon pipeline
        const char* role_icons_json = R"json({
            "companionHash": "roleicon1",
            "companions": [
                {"spellId": 896, "soulId": "war_support", "displayName": "Commander", "description": "Commander (WAR Support) - Tactical buffer.", "iconId": 22, "iconIdV2": 1014},
                {"spellId": 897, "soulId": "war_dps", "displayName": "Berserker", "description": "Berserker (WAR Damage) - Dual Great Axe.", "iconId": 22, "iconIdV2": 1010},
                {"spellId": 898, "soulId": "war_tank", "displayName": "Spartan", "description": "Spartan (WAR Tank) - Polearm and shield.", "iconId": 22, "iconIdV2": 1000},
                {"spellId": 902, "soulId": "whm_healer", "displayName": "Bishop", "description": "Bishop (WHM Healer) - Barrier Cure healer.", "iconId": 22, "iconIdV2": 1038}
            ]
        })json";
        check(st.load_companions_json(role_icons_json), "load_companions_json parses iconId/iconIdV2");
        st.set_companions_enabled(true);
        ActionRecord r_sup{}, r_dps{}, r_tnk{}, r_hlr{};
        check(st.lookup_action(ActionKind::Spell, 896, r_sup) && r_sup.icon_id == 22 && r_sup.icon_id_v2 == 1014,
              "Support Echo resolves native Gold Support icon (22, 1014)");
        check(st.lookup_action(ActionKind::Spell, 897, r_dps) && r_dps.icon_id == 22 && r_dps.icon_id_v2 == 1010,
              "Damage Echo resolves native Red Crossed Swords icon (22, 1010)");
        check(st.lookup_action(ActionKind::Spell, 898, r_tnk) && r_tnk.icon_id == 22 && r_tnk.icon_id_v2 == 1000,
              "Tank Echo resolves native Blue Shield icon (22, 1000)");
        check(st.lookup_action(ActionKind::Spell, 902, r_hlr) && r_hlr.icon_id == 22 && r_hlr.icon_id_v2 == 1038,
              "Healer Echo resolves native Green Healing Cross icon (22, 1038)");
        st.reset_session();
    }

    // SOUL-SPELL-001: Universal Dynamic Spellbook & Necromancer visibility/naming/suppression tests
    {
        using namespace vanacore::soulspire;
        EngineState st;
        st.set_enabled(true);
        const char* dsb_json = R"json({
            "schemaVersion": "1.0.0",
            "spellbookHash": "dsbtest1",
            "spellbooks": [
                {
                    "soulId": "blm_tank",
                    "canonicalKey": "necromancer",
                    "jobId": 4,
                    "branchId": 3,
                    "replaceBaseJobSpells": true,
                    "spells": [
                        {
                            "spellId": 715,
                            "slug": "raise_warrior",
                            "name": "Raise Warrior",
                            "description": "Summons the Dullahan.",
                            "clientMagicType": 2,
                            "clientElement": 7,
                            "clientValidTargets": 1,
                            "serverSkill": 37,
                            "mpCost": 24,
                            "clientCastQuarterSec": 12,
                            "clientRecastQuarterSec": 120,
                            "unlockLevel": 10
                        },
                        {
                            "spellId": 723,
                            "slug": "grave_cleaver",
                            "name": "Grave Cleaver",
                            "description": "Dullahan physical strike.",
                            "clientMagicType": 2,
                            "clientElement": 7,
                            "clientValidTargets": 32,
                            "serverSkill": 37,
                            "mpCost": 16,
                            "clientCastQuarterSec": 6,
                            "clientRecastQuarterSec": 72,
                            "unlockLevel": 10
                        },
                        {
                            "spellId": 731,
                            "slug": "soul_rend",
                            "name": "Soul Rend",
                            "description": "Corse dark burst.",
                            "clientMagicType": 2,
                            "clientElement": 7,
                            "clientValidTargets": 32,
                            "serverSkill": 37,
                            "mpCost": 18,
                            "clientCastQuarterSec": 8,
                            "clientRecastQuarterSec": 72,
                            "unlockLevel": 10
                        }
                    ]
                }
            ]
        })json";

        check(st.load_dynamic_spellbooks_json(dsb_json),
              "load_dynamic_spellbooks_json parses canonical dynamic spellbook JSON");
        check(st.dynamic_spell_count() == 3, "dynamic_spell_count reports 3 loaded spells");
        check(!st.dynamic_spellbook_active(), "dynamic_spellbook_active defaults to false");
        check(st.decide_visibility(ActionKind::Spell, 715) == VisibilityDecision::Hide,
              "dynamic-only spell 715 is hidden when dynamic spellbook is inactive");
        check(st.decide_visibility(ActionKind::Spell, 144) == VisibilityDecision::Unmanaged,
              "base BLM spell Fire (144) stays unmanaged when dynamic spellbook is inactive");

        // Activate Necromancer with Dullahan active: 715 and 723 visible, 731 (Corse) and 144 (Fire) hidden.
        check(st.observe_ssdsb_frame(
                  "active=1|soul=necromancer|level=75|replace_base=1|pet_type=dullahan|pet_alive=1|pet_defeated=0|pet_owned=1|weapon_skill=7|stance=dullahan|allowed=715,723"),
              "observe_ssdsb_frame parses Necromancer Dullahan state");
        check(st.dynamic_spellbook_active(), "dynamic_spellbook_active is true after SSDSB frame");
        check(st.decide_visibility(ActionKind::Spell, 715) == VisibilityDecision::Show,
              "Raise Warrior (715) visible for Necromancer");
        check(st.decide_visibility(ActionKind::Spell, 723) == VisibilityDecision::Show,
              "Grave Cleaver (723) visible while Dullahan active");
        check(st.decide_visibility(ActionKind::Spell, 731) == VisibilityDecision::Hide,
              "Soul Rend (731) hidden while Dullahan active");
        check(st.decide_visibility(ActionKind::Spell, 144) == VisibilityDecision::Hide,
              "traditional BLM Fire (144) hidden while Necromancer replace_base=1");

        ActionRecord rec{};
        check(st.lookup_action(ActionKind::Spell, 723, rec) && rec.name == "Grave Cleaver",
              "lookup_action returns Grave Cleaver for dynamic spell 723");

        // Switch to Corse: 723 hides, 731 shows immediately without relog.
        check(st.observe_ssdsb_frame(
                  "active=1|soul=necromancer|level=75|replace_base=1|pet_type=corse|pet_alive=1|pet_defeated=0|pet_owned=1|weapon_skill=7|stance=corse|allowed=715,731"),
              "observe_ssdsb_frame switches to Corse state");
        check(st.decide_visibility(ActionKind::Spell, 723) == VisibilityDecision::Hide,
              "Grave Cleaver (723) hidden after switching to Corse");
        check(st.decide_visibility(ActionKind::Spell, 731) == VisibilityDecision::Show,
              "Soul Rend (731) visible after switching to Corse");

        // Switch away from Necromancer: base BLM spells immediately restored!
        check(st.observe_ssdsb_frame("active=0|soul=astromancer|replace_base=0|allowed="),
              "observe_ssdsb_frame deactivates dynamic spellbook on Soul change");
        check(!st.dynamic_spellbook_active(), "dynamic_spellbook_active false after Soul change");
        check(st.decide_visibility(ActionKind::Spell, 144) == VisibilityDecision::Unmanaged,
              "base BLM Fire (144) restored after leaving Necromancer");
        check(st.decide_visibility(ActionKind::Spell, 715) == VisibilityDecision::Hide,
              "Necromancer spell 715 hidden after leaving Necromancer");

        // Verify [SSDSB]| chat suppression
        std::vector<std::uint8_t> pkt(23 + 32, 0);
        const char* frame = "[SSDSB]|active=1|soul=necromancer";
        std::memcpy(pkt.data() + 23, frame, std::strlen(frame));
        check(packets::should_suppress_for_game(st, 0x017, pkt.data(), pkt.size()),
              "[SSDSB]| transport frame is suppressed from game chat");

        // Phase 2 + SOUL-ACTION-002: Universal Job & Pet Ability Filtering + Magic List BLU-check bypass
        check(st.observe_ssdsb_frame(
                  "active=1|soul=necromancer|level=20|subjob=1|sublvl=10|replace_base=1|replace_base_abilities=1|pet_type=dullahan|pet_alive=1|allowed=715,723|allowed_abilities=69,70,71,72,73,35"),
              "observe_ssdsb_frame parses replace_base_abilities & allowed_abilities incl. subjob Provoke");
        check(st.is_dynamic_non_blu_spell_allowed(715),
              "Raise Warrior (715) bypasses >=512 BLU-set check in Magic::Populate when active");
        check(st.is_dynamic_non_blu_spell_allowed(723),
              "Grave Cleaver (723) bypasses >=512 BLU-set check while Dullahan active");
        check(st.resolve_dynamic_spell_name("raise WARRIOR", 0) == 715,
              "/ma resolves an allowed dynamic name without a retail DAT name");
        check(st.resolve_dynamic_spell_name("Raise Warrior", 2) == 715 &&
                  st.resolve_dynamic_spell_name("Raise Warrior", 1) == 0,
              "typed magic lookup preserves the requested magic group");
        check(st.resolve_dynamic_spell_name("Fire", 0) == 0,
              "retail names fall back to the native resolver");
        check(st.resolve_dynamic_spell_name("Soul Rend", 0) == -2,
              "dynamic names with an unmet pet requirement fail eligibility");
        check(!st.is_dynamic_non_blu_spell_allowed(731),
              "Corse Soul Rend (731) does NOT bypass >=512 BLU-set check while Dullahan active");
        check(!st.is_dynamic_non_blu_spell_allowed(144),
              "traditional BLM Fire (144) is not a dynamic non-BLU spell");
        // Universal pet command Fight (server 69 -> client 512+69=581) and subjob WAR Provoke (35 -> 547) stay visible
        check(st.decide_visibility(ActionKind::Ability, 512 + 69) == VisibilityDecision::Show,
              "universal pet command Fight (69/581) remains visible for Necromancer");
        check(st.decide_visibility(ActionKind::Ability, 512 + 35) == VisibilityDecision::Show,
              "subjob WAR Provoke (35/547) remains visible for BLM20/WAR10 Necromancer");
        // Traditional BLM Manafont (19 -> 531), Elemental Seal (75 -> 587), and retired Necro ability (405 -> 917) hidden
        check(st.decide_visibility(ActionKind::Ability, 512 + 19) == VisibilityDecision::Hide,
              "unauthorized BLM Manafont (19/531) hidden for Necromancer");
        check(st.decide_visibility(ActionKind::Ability, 512 + 75) == VisibilityDecision::Hide,
              "unauthorized BLM Elemental Seal (75/587) hidden for Necromancer");
        check(st.decide_visibility(ActionKind::Ability, 512 + 405) == VisibilityDecision::Hide,
              "retired Necromancer Summon ability (405/917) hidden");
        // Leaving Necromancer restores base BLM abilities immediately & disables BLU-check bypass
        check(st.observe_ssdsb_frame("active=0|soul=astromancer|replace_base=0|replace_base_abilities=0|allowed=|allowed_abilities="),
              "observe_ssdsb_frame clears ability restriction on Soul change");
        check(!st.is_dynamic_non_blu_spell_allowed(715),
              "BLU-set check bypass disabled when dynamic spellbook is inactive (preserves vanilla BLU)");
        check(st.decide_visibility(ActionKind::Ability, 512 + 19) == VisibilityDecision::Unmanaged,
              "BLM Manafont (19/531) restored when switching away from Necromancer");
    }

    // QA-SOUL-COMPANIONS-001: Shared Soul Icon Mapping & Active Echo Identity Sync ([SSCMP]|E|)
    {
        using namespace vanacore::soulspire;
        EngineState st;
        st.set_enabled(true);
        const char* cmp_json = R"({
            "companionHash": "test_icon_hash",
            "categoryLabel": "Echoes",
            "systemName": "Soul Echoes",
            "companions": [
                {
                    "spellId": 896,
                    "soulId": "war_dps",
                    "canonicalKey": "berserker",
                    "abbreviation": "BRZ",
                    "iconAsset": "assets/crystals/berserker.png",
                    "iconId": 22,
                    "iconIdV2": 1010,
                    "displayName": "Berserker",
                    "description": "Berserker (WAR Damage) - Heavy dual-axe fury"
                },
                {
                    "spellId": 914,
                    "soulId": "pld_tank",
                    "canonicalKey": "defender",
                    "abbreviation": "MRT",
                    "iconAsset": "assets/crystals/aegistemplar.png",
                    "iconId": 22,
                    "iconIdV2": 1000,
                    "displayName": "Martyr",
                    "description": "Martyr (PLD Tank) - Party-intercepting bastion"
                }
            ]
        })";
        check(st.load_companions_json(cmp_json), "load_companions_json parses canonicalKey/abbreviation/iconAsset");
        std::string resolved_asset;
        check(st.resolve_soul_icon_asset("berserker", resolved_asset) &&
                  resolved_asset == "assets/crystals/berserker.png",
              "resolve_soul_icon_asset maps berserker -> assets/crystals/berserker.png");
        check(st.resolve_soul_icon_asset("defender", resolved_asset) &&
                  resolved_asset == "assets/crystals/aegistemplar.png",
              "resolve_soul_icon_asset maps defender -> assets/crystals/aegistemplar.png");
        check(!st.has_active_echoes(), "has_active_echoes starts false");
        check(st.observe_sscmp_frame("E|SET|15728641|berserker|BRZ|Odette"),
              "observe_sscmp_frame parses E|SET active Echo identity");
        check(st.has_active_echoes() && st.active_echo_count() == 1,
              "active_echo_count == 1 after E|SET");
        ActiveEchoIdentity echo{};
        check(st.lookup_active_echo_by_id(15728641u, echo) && echo.soul_key == "berserker" &&
                  echo.abbr == "BRZ" && echo.icon_asset == "assets/crystals/berserker.png",
              "lookup_active_echo_by_id returns authoritative Soul icon asset by entity ID");
        check(!st.lookup_active_echo_by_id(999999u, echo),
              "unrelated player/NPC entity ID never matches an active Echo");
        check(is_echo_entity_id(0x00F00001u) && is_echo_entity_id(0x00FFFFFFu) &&
                  !is_echo_entity_id(0x00F00000u) && !is_echo_entity_id(0x01000000u) &&
                  !is_echo_entity_id(12345u),
              "is_echo_entity_id matches ephemeral PC-range Echo IDs exclusively");
        // Unknown Soul key falls back cleanly to neutral Echo icon asset.
        check(st.observe_sscmp_frame("E|SET|15728643|unknown_future_soul|UNK|Mireille"),
              "E|SET with unmapped Soul key falls back to neutral Echo icon");
        check(st.lookup_active_echo_by_id(15728643u, echo) && echo.icon_asset == kNeutralEchoIconAsset,
              "unmapped Soul key resolves to neutral Echo fallback asset");
        // Entity ID reuse overwrites previous Soul identity immediately with zero stale state.
        check(st.observe_sscmp_frame("E|SET|15728641|defender|MRT|Aldric"),
              "entity ID reuse overwrites previous Echo Soul identity");
        check(st.lookup_active_echo_by_id(15728641u, echo) && echo.soul_key == "defender" &&
                  echo.icon_asset == "assets/crystals/aegistemplar.png",
              "reused entity ID serves new Soul icon without stale identity");
        // 0x0C8 party roster reconciliation prunes dismissed/removed Echoes while keeping active ones.
        const std::uint32_t roster[] = {12345u, 15728641u};
        st.reconcile_party_roster(roster, 2u);
        check(st.active_echo_count() == 1 && st.lookup_active_echo_by_id(15728641u, echo) &&
                  !st.lookup_active_echo_by_id(15728643u, echo),
              "reconcile_party_roster prunes Echoes absent from 0x0C8 party roster");
        check(st.observe_sscmp_frame("E|DEL|15728641"), "observe_sscmp_frame parses E|DEL");
        check(!st.has_active_echoes() && st.active_echo_count() == 0,
              "E|DEL clears active Echo cleanly");
        check(st.observe_sscmp_frame("E|SET|15728642|defender|MRT|Aldric"),
              "second E|SET registers Martyr Echo");
        st.reset_session();
        check(!st.has_active_echoes() && st.active_echo_count() == 0,
              "reset_session clears active Echoes on zone/disconnect");
    }

    // ART-ICON-001: Native Party Soul Icon Resolution for Players (Local + Peer) & Soul Echoes
    {
        using namespace vanacore::soulspire;
        EngineState st;
        st.set_enabled(true);
        const char* id_json = R"({
            "registryHash": "test_hash",
            "souls": [
                {"jobId": 1, "branchId": 2, "key": "Berserker", "displayName": "Berserker", "abbreviation": "BRZ"},
                {"jobId": 1, "branchId": 3, "key": "Spartan", "displayName": "Spartan", "abbreviation": "SPT"},
                {"jobId": 2, "branchId": 2, "key": "Stillwater", "displayName": "Stillwater", "abbreviation": "STW"},
                {"jobId": 7, "branchId": 2, "key": "Martyr", "displayName": "Martyr", "abbreviation": "MRT"},
                {"jobId": 13, "branchId": 2, "key": "Shinobi", "displayName": "Shinobi", "abbreviation": "SHN"},
                {"jobId": 20, "branchId": 3, "key": "UnmappedFuture", "displayName": "UnmappedFuture", "abbreviation": "UMF"}
            ]
        })";
        check(st.load_identities_json(id_json, "unit_test"), "load_identities_json loads test Souls");
        const char* canonical_cmp_json = R"({
            "companionHash": "test_hash",
            "companions": [
                {"spellId": 897, "jobId": 1, "branchId": 2, "soulId": "war_dps", "canonicalKey": "berserker", "internalKey": "berserker", "displayName": "Berserker", "iconAsset": "assets/crystals/berserker.png"},
                {"spellId": 898, "jobId": 1, "branchId": 3, "soulId": "war_tank", "canonicalKey": "spartan", "internalKey": "spartan", "displayName": "Spartan", "iconAsset": "assets/crystals/spartan.png"},
                {"spellId": 900, "jobId": 2, "branchId": 2, "soulId": "mnk_healer", "canonicalKey": "chiweaver", "internalKey": "chiweaver", "displayName": "Stillwater", "iconAsset": "assets/crystals/chiweaver.png"},
                {"spellId": 915, "jobId": 7, "branchId": 2, "soulId": "pld_tank", "canonicalKey": "defender", "internalKey": "aegistemplar", "displayName": "Martyr", "iconAsset": "assets/crystals/aegistemplar.png"},
                {"spellId": 933, "jobId": 13, "branchId": 2, "soulId": "nin_dps", "canonicalKey": "kurogane", "internalKey": "kurogane", "displayName": "Shinobi", "iconAsset": "assets/crystals/kurogane.png"}
            ]
        })";
        check(st.load_companions_json(canonical_cmp_json),
              "load_companions_json indexes jobId/branchId, canonicalKey, internalKey, and displayName");

        std::string icon;
        // Local player Lv 75 WAR Berserker -> berserker.png
        st.set_active_soul(1001u, 1, 2, 75, true, "packet_1ff", 100);
        check(st.resolve_party_member_icon_asset(1001u, icon) && icon == "assets/crystals/berserker.png",
              "local player Lv75 WAR Berserker resolves to assets/crystals/berserker.png");

        // Dynamic Soul switch -> immediately updates to spartan.png without relog
        st.set_active_soul(1001u, 1, 3, 75, true, "packet_1ff", 200);
        check(st.resolve_party_member_icon_asset(1001u, icon) && icon == "assets/crystals/spartan.png",
              "local player Soul switch immediately updates icon to spartan.png");

        // Local player MNK Stillwater -> chiweaver.png (divergent filename from soul-companions.json, no guessing)
        st.set_active_soul(1001u, 2, 2, 75, true, "packet_1ff", 250);
        check(st.resolve_party_member_icon_asset(1001u, icon) && icon == "assets/crystals/chiweaver.png",
              "local player MNK Stillwater resolves to canonical assets/crystals/chiweaver.png");

        // Local player below Lv 10 -> no icon (never wrong fallback)
        st.set_active_soul(1001u, 1, 2, 9, true, "packet_1ff", 300);
        check(!st.resolve_party_member_icon_asset(1001u, icon),
              "local player below Lv10 displays no party Soul icon");

        // Local player with no assigned Soul (branch 0) -> no icon
        st.set_active_soul(1001u, 1, 0, 75, true, "packet_1ff", 400);
        check(!st.resolve_party_member_icon_asset(1001u, icon),
              "local player without assigned Soul displays no party Soul icon");

        // Peer party member PLD Martyr -> aegistemplar.png, NIN Shinobi -> kurogane.png
        st.upsert_peer_soul(2002u, 7, 2, 75, 500);
        check(st.resolve_party_member_icon_asset(2002u, icon) && icon == "assets/crystals/aegistemplar.png",
              "peer party player PLD Martyr resolves to canonical assets/crystals/aegistemplar.png");
        st.upsert_peer_soul(2004u, 13, 2, 75, 550);
        check(st.resolve_party_member_icon_asset(2004u, icon) && icon == "assets/crystals/kurogane.png",
              "peer party player NIN Shinobi resolves to canonical assets/crystals/kurogane.png");

        // Unmapped Soul must fail cleanly (never fabricate assets/crystals/<name>.png)
        st.upsert_peer_soul(2005u, 20, 3, 75, 560);
        check(!st.resolve_party_member_icon_asset(2005u, icon),
              "unmapped Soul fails cleanly instead of fabricating unverified crystal filename");

        // Peer party member below Lv 10 -> no icon
        st.upsert_peer_soul(2003u, 1, 2, 5, 600);
        check(!st.resolve_party_member_icon_asset(2003u, icon),
              "peer party player below Lv10 displays no party Soul icon");

        // Unknown player entity ID -> no icon (never echo_neutral)
        check(!st.resolve_party_member_icon_asset(9999u, icon),
              "unknown player entity ID never resolves to echo_neutral or fallback Soul");

        // Unknown Echo entity ID -> echo_neutral.png
        check(st.resolve_party_member_icon_asset(0x00F00009u, icon) && icon == kNeutralEchoIconAsset,
              "unknown Echo entity ID resolves to echo_neutral.png");
    }

    // Berserker Dual-2H holstered crossed-back X matrix math (proper det=+1 rotation + X mirror + back depth sep)
    {
        using namespace vanacore::soulspire;
        auto approx = [](float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; };
        auto det3 = [](const float* m) {
            return m[0] * (m[5] * m[10] - m[6] * m[9]) -
                   m[1] * (m[4] * m[10] - m[6] * m[8]) +
                   m[2] * (m[4] * m[9] - m[5] * m[8]);
        };

        // World-rotated non-swiveling character basis (root b0 / SK2 tag 0x01 runtime layout):
        //   row0 = +Right, row1 = +Down, row2 = +Back
        const float yaw = 35.0f * 3.14159265f / 180.0f;
        const float cy = std::cos(yaw), sy = std::sin(yaw);
        const float right_w[3] = {  cy, 0.0f,  sy };
        const float down_w[3]  = { 0.0f, 1.0f, 0.0f };
        const float back_w[3]  = { -sy, 0.0f,  cy };
        const float root_m[16] = {
            right_w[0], right_w[1], right_w[2], 0.0f, // row0 = +Right
            down_w[0],  down_w[1],  down_w[2],  0.0f, // row1 = +Down
            back_w[0],  back_w[1],  back_w[2],  0.0f, // row2 = +Back
            9.5f, -0.1f, -5.2f, 1.0f,
        };
        const float spine_t[3] = { 10.0f, -1.0f, -5.0f };

        // Local weapon on back (in logical Right/Down/Back frame): 26 deg diagonal roll + 20 deg lean
        const float roll  = 26.0f * 3.14159265f / 180.0f;
        const float pitch = 20.0f * 3.14159265f / 180.0f;
        const float cr = std::cos(roll), sr = std::sin(roll);
        const float cp = std::cos(pitch), sp = std::sin(pitch);
        const float lx[3] = {  cr,  sr * cp,  sr * sp };
        const float ly[3] = { -sr,  cr * cp,  cr * sp };
        const float lz[3] = { 0.0f,    -sp,       cp  };
        const float lp[3] = { -0.04f, 0.055f, 0.135f }; // left of spine, slightly down, behind back (+Back)
        auto to_world_dir = [&](const float v[3], float out[4]) {
            out[0] = v[0] * right_w[0] + v[1] * down_w[0] + v[2] * back_w[0];
            out[1] = v[0] * right_w[1] + v[1] * down_w[1] + v[2] * back_w[1];
            out[2] = v[0] * right_w[2] + v[1] * down_w[2] + v[2] * back_w[2];
            out[3] = 0.0f;
        };
        float main_m[16]{};
        to_world_dir(lx, main_m + 0);
        to_world_dir(ly, main_m + 4);
        to_world_dir(lz, main_m + 8);
        main_m[12] = spine_t[0] + lp[0] * right_w[0] + lp[1] * down_w[0] + lp[2] * back_w[0];
        main_m[13] = spine_t[1] + lp[0] * right_w[1] + lp[1] * down_w[1] + lp[2] * back_w[1];
        main_m[14] = spine_t[2] + lp[0] * right_w[2] + lp[1] * down_w[2] + lp[2] * back_w[2];
        main_m[15] = 1.0f;

        float sub_m[16]{};
        check(compute_crossed_back_weapon_matrix(main_m, root_m, spine_t, 0.038f, sub_m),
              "compute_crossed_back_weapon_matrix succeeds on runtime basis (row0=Right, row1=Down, row2=Back)");
        check(approx(det3(sub_m), 1.0f, 1e-3f),
              "crossed-back sub matrix preserves det=+1 (no inverted triangle winding)");

        auto proj_logical = [&](const float v[3], float out[3]) {
            out[0] = v[0] * right_w[0] + v[1] * right_w[1] + v[2] * right_w[2];
            out[1] = v[0] * down_w[0]  + v[1] * down_w[1]  + v[2] * down_w[2];
            out[2] = v[0] * back_w[0]  + v[1] * back_w[1]  + v[2] * back_w[2];
        };
        const float rel_sub[3] = { sub_m[12] - spine_t[0], sub_m[13] - spine_t[1], sub_m[14] - spine_t[2] };
        float lp_sub[3]{}, lx_sub[3]{}, ly_sub[3]{}, lz_sub[3]{};
        proj_logical(rel_sub, lp_sub);
        proj_logical(sub_m + 0, lx_sub);
        proj_logical(sub_m + 4, ly_sub);
        proj_logical(sub_m + 8, lz_sub);

        check(approx(lp_sub[0], -lp[0]) && approx(lp_sub[1], lp[1]) && approx(lp_sub[2], lp[2] + 0.038f),
              "crossed-back sub origin mirrors Left<->Right across row0, stays behind back, and adds +0.038m Back depth along row2");
        check(approx(ly_sub[0], -ly[0]) && approx(ly_sub[1], ly[1]) && approx(ly_sub[2], ly[2]),
              "crossed-back sub shaft mirrors Left<->Right diagonal while preserving Down and Forward/Back lean");
        check(approx(lx_sub[2], lx[2]) && approx(ly_sub[2], ly[2]) && approx(lz_sub[2], lz[2]),
              "in-plane back-normal rotation preserves Back depth on ALL 3 weapon basis rows (zero V-flare / head-clipping across weapon models)");

        // Rigid local delta lock: M_sub(frame) = X_cross * M_main(frame) keeps exact 0.038m parallel separation during run strides
        float x_cross[16]{}, sub_replayed[16]{};
        check(compute_local_rigid_delta(sub_m, main_m, x_cross),
              "compute_local_rigid_delta succeeds on valid rigid weapon matrices");
        check(apply_local_rigid_delta(x_cross, main_m, sub_replayed),
              "apply_local_rigid_delta replays exact standing crossed-back matrix");
        bool exact_replay = true;
        for (int i = 0; i < 16; ++i) {
            if (!approx(sub_replayed[i], sub_m[i], 1e-3f))
                exact_replay = false;
        }
        check(exact_replay, "apply_local_rigid_delta(X_cross, main_m) matches sub_m elementwise");

        // Simulate a stride twist (+15 deg yaw) + forward lean (+20 deg pitch) + sway (+5 cm) applied to main_m
        const float syaw = 15.0f * 3.14159265f / 180.0f;
        const float csy = std::cos(syaw), ssy = std::sin(syaw);
        const float stride_t[16] = {
            csy, 0.0f, -ssy, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            ssy, 0.0f,  csy, 0.0f,
            0.05f, 0.02f, -0.03f, 1.0f,
        };
        float main_stride[16]{}, sub_stride[16]{};
        check(apply_local_rigid_delta(main_m, stride_t, main_stride) &&
              apply_local_rigid_delta(x_cross, main_stride, sub_stride),
              "locked X_cross applies cleanly to a striding main weapon matrix");
        const float back_stride[3] = {
            back_w[0] * csy + back_w[2] * ssy,
            back_w[1],
           -back_w[0] * ssy + back_w[2] * csy,
        };
        auto xform_pt = [](const float p[3], const float m[16], float out[3]) {
            out[0] = p[0] * m[0] + p[1] * m[4] + p[2] * m[8]  + m[12];
            out[1] = p[0] * m[1] + p[1] * m[5] + p[2] * m[9]  + m[13];
            out[2] = p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14];
        };
        const float test_pts[3][3] = { {0.0f, 0.7f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, -0.7f, 0.0f} };
        bool locked_sep_ok = true;
        for (const auto& pt : test_pts) {
            float pm[3]{}, ps[3]{};
            xform_pt(pt, main_stride, pm);
            xform_pt(pt, sub_stride, ps);
            const float sep = (ps[0] - pm[0]) * back_stride[0] +
                              (ps[1] - pm[1]) * back_stride[1] +
                              (ps[2] - pm[2]) * back_stride[2];
            if (!approx(sep, 0.038f, 1e-3f))
                locked_sep_ok = false;
        }
        check(locked_sep_ok, "locked X_cross preserves exact 0.038m parallel back separation at top, center, and bottom during stride");

        const float root_neg_back[16] = {
             right_w[0],  right_w[1],  right_w[2], 0.0f,
             down_w[0],   down_w[1],   down_w[2],  0.0f,
            -back_w[0],  -back_w[1],  -back_w[2],  0.0f,
            root_m[12], root_m[13], root_m[14], 1.0f,
        };
        float sub_neg_back[16]{};
        check(compute_crossed_back_weapon_matrix(main_m, root_neg_back, spine_t, 0.038f, sub_neg_back),
              "compute_crossed_back_weapon_matrix handles negated row2 (-Back) consistently");
        const float rel_neg[3] = {
            sub_neg_back[12] - spine_t[0], sub_neg_back[13] - spine_t[1], sub_neg_back[14] - spine_t[2]
        };
        float lp_neg[3]{};
        proj_logical(rel_neg, lp_neg);
        check(approx(lp_neg[0], -lp[0]) && approx(lp_neg[1], lp[1]) && approx(lp_neg[2], lp[2] + 0.038f),
              "crossed-back sub origin still offsets +0.038m behind back even when row2 points forward");

        const float zero_basis[16]{};
        check(!compute_crossed_back_weapon_matrix(main_m, zero_basis, spine_t, 0.038f, sub_m),
              "compute_crossed_back_weapon_matrix fails closed on degenerate zero basis matrix");
        check(!compute_local_rigid_delta(sub_m, zero_basis, x_cross),
              "compute_local_rigid_delta fails closed on degenerate zero reference matrix");
    }

    printf("\n%s (%d failed)\n", g_failed == 0 ? "PASS" : "FAIL", g_failed);
    return g_failed == 0 ? 0 : 1;
}
