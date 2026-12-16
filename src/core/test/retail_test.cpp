#include "../soulspire/retail.hpp"
#include <cstdio>
#include <fcntl.h>
#include <io.h>

using namespace vanacore::soulspire;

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
        if (size < 0x320000 || !retail::matches(p, code.data(), 0x10000000) ||
            retail::identify(argv[1], p.stamp + 1, p.image))
            return 3;
        for (const auto& call : p.calls) {
            code[call.site + 1] ^= 1;
            if (retail::matches(p, code.data(), 0x10000000))
                return 4;
            code[call.site + 1] ^= 1;
        }
        for (const auto& ref : p.refs) {
            code[ref.operand] ^= 1;
            if (retail::matches(p, code.data(), 0x10000000))
                return 5;
            code[ref.operand] ^= 1;
        }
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
