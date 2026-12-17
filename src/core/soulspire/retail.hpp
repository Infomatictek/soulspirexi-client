#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "state.hpp"
#include "../scan.hpp"
#include "../sigs.hpp"

#pragma comment(lib, "bcrypt.lib")

namespace vanacore::soulspire::retail {
struct Profile { const char* id; const char* digest; unsigned size, stamp, image; };
struct Requirement { const char* id; unsigned cap; };
#include "retail.inc"

// The fingerprint selects the reviewed ABI. VanaCore discovers the layout in the loaded image.
// Resolve before applying any patches. Reject missing, ambiguous or disagreeing references.
inline bool resolve(Adapter& out, std::uintptr_t text, unsigned length, unsigned begin,
                    unsigned load_base, unsigned image, const char*& failed)
{
    auto unique = [&](const char* pattern) {
        const auto first = scan::find(text, length, pattern);
        return first && !scan::find(text, length, pattern, 1) ? first : 0;
    };
    for (const auto& loc : locators) {
        failed = loc.name;
        const auto at = unique(loc.pattern);
        if (!at)
            return false;
        unsigned rva = begin + static_cast<unsigned>(at - text);
        if (loc.operand >= 0) {
            const auto other = unique(loc.witness);
            const auto value = scan::operand(at, loc.operand);
            rva = value - load_base;
            if (!other || other == at || scan::operand(other, 8) != value ||
                rva < begin + length || rva > image - 4 || rva % 4)
                return false;
        } else if (loc.callee && rva + 5 + scan::operand(at, 1) != out.*loc.callee) {
            return false;
        }
        out.*loc.field = rva;
    }
    failed = nullptr;
    return true;
}

inline const Profile* identify(const wchar_t* path, unsigned stamp, unsigned image)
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

inline const Adapter* select(HMODULE module, Adapter& result, const char*& failed)
{
    failed = "fingerprint";
    const auto build = sigs::build(module);
    wchar_t path[1024]{};
    DWORD size = GetModuleFileNameW(module, path, 1024);
    if (!size || size >= 1024)
        return nullptr;
    const auto* p = identify(path, build.timestamp, build.image_size);
    if (!p)
        return nullptr;
    failed = "code section";
    const auto* base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    const auto* section = IMAGE_FIRST_SECTION(pe);
    for (unsigned i = 0; i < pe->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::memcmp(section->Name, ".text\0\0\0", 8) != 0)
            continue;
        const unsigned start = section->VirtualAddress, length = section->Misc.VirtualSize;
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE) || start >= p->image || length > p->image - start)
            return nullptr;
        result.id = p->id;
        const auto address = reinterpret_cast<std::uintptr_t>(module);
        return resolve(result, address + start, length, start, address, p->image, failed) ? &result : nullptr;
    }
    return nullptr;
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
