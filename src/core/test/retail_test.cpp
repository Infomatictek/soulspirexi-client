#include "../soulspire/retail.hpp"
#include <cstdio>
#include <fcntl.h>
#include <io.h>

using namespace vanacore::soulspire;
// The range scanner does not use the module logger.
namespace vanacore::sigs { void note_scan(HMODULE, const char*, std::uintptr_t) {} }

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2)
        return 2;
    _setmode(_fileno(stdin), _O_BINARY);
    std::vector<std::uint8_t> code(16 << 20);
    const auto size = fread(code.data(), 1, code.size(), stdin);
    for (const auto& p : retail::profiles) {
        if (retail::identify(argv[1], p.stamp, p.image) != &p)
            continue;
        retail::Adapter out{};
        const char* failed = nullptr;
        auto text = reinterpret_cast<std::uintptr_t>(code.data() + 4096);
        auto check = [&] { return retail::resolve(out, text, size - 4096, 4096, 0x10000000, p.image, failed); };
        if (size < 0x320000 || !check() || retail::identify(argv[1], p.stamp + 1, p.image)) {
            printf("Failed discovery %s\n", failed ? failed : "image");
            return 3;
        }
        const auto good = out;
        for (const auto& loc : retail::locators) {
            if (loc.callee) {
                code[good.*loc.field + 1] ^= 1;
                if (check() || failed != loc.name)
                    return 4;
                code[good.*loc.field + 1] ^= 1;
            } else if (loc.operand >= 0) {
                auto at = vanacore::scan::find(text, size - 4096, loc.pattern);
                auto& value = *reinterpret_cast<std::uint8_t*>(at + loc.operand);
                value ^= 4;
                if (check() || failed != loc.name)
                    return 5;
                value ^= 4;
            }
        }
        const auto first = good.*retail::locators[0].field;
        std::memcpy(code.data() + size, code.data() + first, 48);
        if (retail::resolve(out, text, size - 4096 + 48, 4096, 0x10000000, p.image, failed))
            return 10;
        std::vector<HookStatus> observed;
        unsigned caps = 0x3f7fff;
        for (const auto& r : retail::required)
            if (r.cap != 2)
                observed.push_back({r.id, "", "", "", 0, true, 0, ""});
        if (observed.size() != 30)
            return 6;
        retail::reconcile(observed, caps);
        if (observed.size() != 37 || caps != 0x3f7ffd)
            return 7;
        observed.push_back(observed.front());
        retail::reconcile(observed, caps);
        if (observed.front().installed || observed.size() != 37)
            return 8;
        printf("%s identity, live layout, negative guards and reconciliation passed (offline)\n", p.id);
        return 0;
    }
    return 9;
}
