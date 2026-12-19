#include "../src/core/soulspire/spell_menu.hpp"
#include <cassert>
#include <iostream>

using namespace vanacore::soulspire;

int main()
{
    EngineState state;
    state.set_enabled(true);
    auto grant = [](std::uint8_t job, std::uint8_t branch, std::uint16_t id, std::uint8_t level) {
        return VisibilityRecord{job, branch, ActionKind::Spell, id, level, VisibilityRuleAction::Show};
    };
    auto hidden = grant(3, 1, 42, 10);
    hidden.action = VisibilityRuleAction::Hide;
    state.replace_visibility({grant(3,1,109,10), grant(3,1,113,10), grant(3,3,109,10),
        grant(3,3,113,20), hidden, grant(3,1,896,10), grant(3,1,1024,10),
        grant(16,2,690,10), grant(4,2,57,10), grant(13,1,320,10)});
    std::vector<std::uint8_t> table(1024 * 100, 0xff);
    auto ptr = [&](unsigned id) { return table.data() + id * 100; };
    for (unsigned i = 1; i < 1024; ++i) {
        auto* p = ptr(i);
        p[0] = static_cast<std::uint8_t>(i);
        p[1] = static_cast<std::uint8_t>(i >> 8);
        p[10] = i == 109 ? 40 : 30;
        p[11] = 0;
        p[68] = 1;
    }
    ptr(690)[46] = 94; ptr(690)[47] = 0; ptr(690)[10] = 145;
    const auto stock = table;
    MagicOriginals saved;
    auto refresh = [&] {
        for (const auto& [id, row] : saved)
            std::memcpy(ptr(id), row.data(), row.size());
        saved.clear();
        unsigned level{};
        const auto rules = state.spell_menu_unlocks(level);
        apply_soul_spells(table.data(), saved, rules, level);
    };
    auto activate = [&](int job, int branch, int level) {
        const auto before = state.spell_menu_key();
        state.set_active_soul(1, job, branch, level, true, "test", 0);
        assert(before != state.spell_menu_key());
        refresh();
    };
    activate(3,1,9);
    assert(table == stock);
    activate(3,1,12);
    assert(saved.size() == 2);
    for (auto id : {109,113}) {
        const auto* p = ptr(id);
        assert(p[20] == 10 && !p[21] && !p[68]);
        assert(p[10] == (id == 109 ? 40 : 30) && !p[11] && p[12] == 4 && p[13] == 72);
        for (int i = 0; i < 100; ++i)
            if (i != 20 && i != 21 && i != 68 && i != 12 && i != 13)
                assert(p[i] == stock[id * 100 + i]);
    }
    activate(3,3,12);
    assert(saved.size() == 1 && ptr(109)[10] == 0 && ptr(113)[20] == 255);
    activate(3,3,20);
    assert(saved.size() == 2 && ptr(113)[20] == 20 && ptr(113)[10] == 30);
    activate(3,2,20);
    assert(table == stock);
    activate(4,2,20);
    assert(table == stock);
    activate(16,2,10);
    assert(ptr(690)[10] == 29 && ptr(690)[46] == 10 && ptr(690)[68] == 1);
    activate(16,2,47);
    assert(ptr(690)[10] == 73);
    state.update_live_job_level(16,9);
    refresh();
    assert(table == stock);
    activate(13,1,10);
    assert(ptr(320)[40] == 10 && ptr(320)[68] == 1);
    state.clear_active_soul("zone");
    refresh();
    assert(table == stock);
    activate(3,1,10);
    auto key = state.spell_menu_key();
    state.clear_visibility();
    assert(key != state.spell_menu_key());
    refresh();
    assert(table == stock);
    state.replace_visibility({grant(3,1,109,10)});
    ptr(109)[0] = 0;
    refresh();
    assert(saved.empty());
    std::cout << "Scoped spell resources and restoration passed\n";
}
