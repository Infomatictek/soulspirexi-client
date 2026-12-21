#include <cstdio>
#include <cstdlib>

namespace {
int g_failed = 0;

void check(bool ok, const char* what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++g_failed;
}
} // namespace

#include "../src/core/test/ranged_equipment_test.hpp"

int main()
{
    check_ranged_equipment();
    std::printf("\n%s (%d failed)\n", g_failed == 0 ? "PASS" : "FAIL", g_failed);
    return g_failed == 0 ? 0 : 1;
}
