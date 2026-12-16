#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "state.hpp"

#pragma comment(lib, "bcrypt.lib")

namespace vanacore::soulspire::retail {
struct Window { unsigned at, ignore, hash; };
struct Reference { unsigned value, operand; };
struct Call { unsigned site, target; };
struct Requirement { const char* id; unsigned cap; };
#include "retail.inc"

// File identity authorizes a reviewed layout. Live checks catch already modified sites.
// The small window checksum is a relocation-aware sanity check, never a trust anchor.
inline bool matches(const Adapter& p, const std::uint8_t* image, unsigned address)
{
    auto word = [&](unsigned pos) {
        unsigned result;
        std::memcpy(&result, image + pos, sizeof(result));
        return result;
    };
    for (const auto& w : p.windows) {
        unsigned hash = 2166136261u;
        for (unsigned i = 0; i < 12; ++i)
            if (!(w.ignore & (1u << i)))
                hash = (hash ^ image[w.at + i]) * 16777619u;
        if (hash != w.hash)
            return false;
    }
    for (const auto& ref : p.refs)
        if (word(ref.operand) != address + ref.value)
            return false;
    for (const auto& call : p.calls)
        if (image[call.site] != 0xe8 || call.site + 5 + word(call.site + 1) != call.target)
            return false;
    return true;
}

inline const Adapter* identify(const wchar_t* path, unsigned stamp, unsigned image)
{
    for (const auto& p : profiles) {
        if (stamp != p.stamp || image != p.image)
            continue;
        std::vector<UCHAR> buffer(p.size);
        HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return nullptr;
        LARGE_INTEGER length{};
        DWORD read = 0;
        const bool ok = GetFileSizeEx(file, &length) && length.QuadPart == p.size &&
            ReadFile(file, buffer.data(), p.size, &read, nullptr) && read == p.size;
        CloseHandle(file);
        UCHAR hash[32]{};
        if (!ok || BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, buffer.data(), p.size, hash, sizeof(hash)) < 0)
            return nullptr;
        char hex[65]{};
        for (unsigned i = 0; i < sizeof(hash); ++i)
            sprintf_s(hex + i * 2, 3, "%02X", static_cast<unsigned>(hash[i]));
        if (std::strcmp(hex, p.digest) == 0)
            return &p;
    }
    return nullptr;
}

inline const Adapter* select(HMODULE module)
{
    const auto* base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    wchar_t path[1024]{};
    DWORD size = GetModuleFileNameW(module, path, 1024);
    if (!size || size >= 1024)
        return nullptr;
    const auto* p = identify(path, pe->FileHeader.TimeDateStamp, pe->OptionalHeader.SizeOfImage);
    return p && matches(*p, base, reinterpret_cast<std::uintptr_t>(module)) ? p : nullptr;
}

inline void reconcile(std::vector<HookStatus>& observed, unsigned& caps)
{
    std::vector<HookStatus> result;
    for (const auto& req : required) {
        const HookStatus* found = nullptr;
        unsigned count = 0;
        for (const auto& status : observed)
            if (status.id == req.id) {
                ++count;
                found = &status;
            }
        if (count == 1)
            result.push_back(*found);
        else
            result.push_back({req.id, "required", "soulspire", "pending", 0, false, 0,
                              count ? "duplicate registration" : "missing registration"});
        if (!result.back().installed)
            caps &= ~req.cap;
    }
    observed.swap(result);
}
} // namespace vanacore::soulspire::retail
