#include "../src/core/equipdesc.hpp"

#include <cassert>

int main()
{
    using namespace vanacore::equipdesc;
    const auto original = ascii("DMG:14 Delay:390\nHP recovered while healing +4");
    const auto patched = ascii("DMG:14 Delay:390\nHP recovered while healing +4\n"
                               "[Penitent Lv.10]\nDivine Magic skill +5\nShot damage +5%");
    assert(patched == original);
    assert(fingerprint(patched) == fingerprint(original));
    const auto stats = parse(patched);
    assert(stats.size() == 1 && stats.front().value == 4);
    assert(ascii("STR+2\n[Other]\nDEX+3") == "STR+2\n[Other]\nDEX+3");
    assert(ascii(nullptr).empty());
}
