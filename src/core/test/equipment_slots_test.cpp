#include "../soulspire/state.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

using vanacore::soulspire::EngineState;

int run_equipment_slots_tests(int argc, char** argv)
{
    if (argc != 2) return 2;
    std::ifstream file(argv[1]);
    std::string config{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    EngineState state;
    if (!state.load_weapon_config_json(config)) return 2;
    state.set_enabled(true);
    int cases = 0;
    const auto expect = [&](int slot, int item, bool allowed) {
        if (state.allows_equipment_slot(slot, item) != allowed)
            throw std::runtime_error("unexpected decision for item " + std::to_string(item));
        ++cases;
    };
    constexpr int sword = 16535, axe = 16640, greatAxe = 16704, spear = 16859, shield = 12289;
    for (int job = 1; job <= 22; ++job) {
        for (int soul = 1; soul <= 3; ++soul) {
            state.set_active_soul(1, job, soul, 75, true, "test", 1);
            const bool ber = job == 1 && soul == 2;
            const bool spt = job == 1 && soul == 3;
            const bool spf = job == 11 && soul == 3;
            const bool blw = job == 19 && soul == 2;
            expect(0, sword, !ber && !spt && !spf && !blw);
            expect(0, axe, !ber && !spt && !spf && !blw);
            expect(0, greatAxe, !spt && !spf && !blw);
            expect(0, spear, !ber && !spf && !blw);
            expect(1, sword, !ber && !spt && !spf && !blw);
            expect(1, shield, !ber && !spf && !blw);
            expect(1, greatAxe, !spt && !spf && !blw);
            expect(2, 17152, !spf && !blw);
            expect(2, 17248, !spf && !blw);
            expect(3, 17316, !spf && !blw);
            expect(0, 0, true);
        }
    }
    state.set_active_soul(1, 1, 2, 10, true, "test", 2);
    constexpr unsigned warrior = 1u << 1;
    constexpr unsigned other_jobs = (1u << 7) | (1u << 8); // PLD/DRK
    constexpr int ragnarok = 18282;
    const auto expect_jobs = [&](unsigned slots, int item, unsigned jobs) {
        if (((warrior | other_jobs) & ~state.restricted_equipment_job(
                static_cast<std::uint16_t>(slots), static_cast<std::uint16_t>(item))) != jobs)
            throw std::runtime_error("unexpected display jobs for item " + std::to_string(item));
        ++cases;
    };
    expect_jobs(1, ragnarok, other_jobs);
    expect_jobs(1, greatAxe, warrior | other_jobs);
    expect_jobs(0x10, ragnarok, warrior | other_jobs);
    expect_jobs(3, sword, other_jobs);
    expect(0, sword, false);
    state.update_live_job_level(1, 9);
    expect_jobs(1, ragnarok, warrior | other_jobs);
    expect(0, sword, true);
    state.update_live_job_level(1, 10);
    expect(0, sword, false);
    state.update_live_job_level(2, 10);
    expect(0, sword, true);
    state.clear_active_soul("zone");
    expect_jobs(1, ragnarok, warrior | other_jobs);
    expect(0, sword, true);
    std::cout << cases << " native Soul policy decisions passed\n";
    return 0;
}

int main(int argc, char** argv)
{
    try {
        return run_equipment_slots_tests(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    } catch (...) {
        std::cerr << "unexpected non-standard exception\n";
        return 1;
    }
}
