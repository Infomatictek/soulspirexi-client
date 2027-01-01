#include "../src/core/soulspire/spell_menu.hpp"
#ifdef NDEBUG
#error Spell menu tests require assertions
#endif
#include <cassert>
#include <iostream>

using namespace vanacore::soulspire;

int main()
{
    static_assert(kit_unlock(9) == 9 && kit_unlock(10) == 10 && kit_unlock(19) == 10);
    static_assert(kit_unlock(20) == 20 && kit_unlock(74) == 70 && kit_unlock(75) == 75);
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
    ptr(690)[2] = 6; ptr(690)[3] = 0; // Blue Magic
    ptr(690)[46] = 94; ptr(690)[47] = 0; ptr(690)[10] = 145;
    ptr(109)[24] = 41; ptr(109)[25] = 0; // RDM
    ptr(109)[58] = 62; ptr(109)[59] = 0; // RUN
    ptr(113)[54] = 42; ptr(113)[55] = 0; // SCH
    const auto stock = table;
    MagicOriginals saved;
    auto refresh = [&] {
        for (const auto& [id, row] : saved)
            std::memcpy(ptr(id), row.data(), row.size());
        saved.clear();
        unsigned level{};
        const auto rules = state.spell_menu_unlocks(level);
        apply_soul_spells(table.data(), saved, rules, level, (state.spell_menu_key() & EngineState::FreeCastReady) != 0);
    };
    auto activate = [&](std::uint8_t job, std::uint8_t branch, std::uint8_t level) {
        const auto before = state.spell_menu_key();
        state.set_active_soul(1, job, branch, level, true, "test", 0);
        assert(before != state.spell_menu_key());
        refresh();
    };
    {
        auto inherited = table;
        auto* cure = inherited.data() + 200;
        cure[20] = 11;
        cure[21] = 0;
        cure[24] = 14;
        const auto original = inherited;
        ActiveSoul soul{};
        soul.job = 3;
        soul.branch = 1;
        soul.effective_level = 10;
        soul.known = true;
        MagicOriginals changes;
        apply_inherited_milestones(inherited.data(), changes, soul);
        assert(cure[20] == 10 && cure[24] == 14 && changes.count(2) == 1);
        for (const auto& [id, row] : changes)
            std::memcpy(inherited.data() + id * 100, row.data(), row.size());
        assert(inherited == original);
        soul.branch = 0;
        changes.clear();
        apply_inherited_milestones(inherited.data(), changes, soul);
        assert(changes.empty());

        soul.branch = 1;
        soul.effective_level = 70;
        cure[20] = 74;
        auto* capstone = inherited.data() + 300;
        capstone[20] = 75;
        capstone[21] = 0;
        const auto before = inherited;
        apply_inherited_milestones(inherited.data(), changes, soul);
        assert(changes.size() == 1 && cure[20] == 70 && capstone[20] == 75);
        assert(inherited[420] == 0xff && inherited[421] == 0xff);
        for (const auto& [id, row] : changes)
            std::memcpy(inherited.data() + id * 100, row.data(), row.size());
        assert(inherited == before);
        changes.clear();
        for (auto level : {9, 75}) {
            soul.effective_level = static_cast<std::uint8_t>(level);
            apply_inherited_milestones(inherited.data(), changes, soul);
            assert(changes.empty() && inherited == before);
        }
        soul.effective_level = 70;
        changes.emplace(2, MagicRow{}); // Already owned by the custom spellbook.
        apply_inherited_milestones(inherited.data(), changes, soul);
        assert(inherited == before);
    }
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
    activate(3,1,9);
    assert(table == stock);
    activate(3,1,12);
    activate(3,1,50);
    const auto normal = state.spell_menu_key();
    state.observe_ward_status("grace=1;matins=1;solace=2");
    assert(normal != state.spell_menu_key());
    refresh();
    for (auto id : {109,113}) assert(!ptr(id)[10] && !ptr(id)[11] && !ptr(id)[12] && ptr(id)[13]==72);
    state.update_live_job_level(1,75);
    state.update_live_job_level(3,50);
    state.set_active_soul(0,3,1,50,true,"packet_1ff",0);
    assert(!(state.spell_menu_key() & EngineState::FreeCastReady));
    state.observe_ward_status("matins=1");
    state.observe_ward_status("matins=0;solace=2");
    assert(normal == state.spell_menu_key());
    refresh();
    assert(ptr(109)[10]==40 && ptr(113)[10]==30 && ptr(109)[12]==4);
    activate(3,1,12);
    const auto static_key = state.spell_menu_key();
    assert(!state.observe_ssdsb_frame("active=1|replace_base=1|soul=astromancer|allowed=144"));
    assert(state.spell_menu_key() == static_key);
    refresh();
    assert(saved.size() == 2);
    assert(state.observe_ssdsb_frame("active=0|replace_base=0"));
    refresh();
    assert(saved.size() == 2);
    state.set_enabled(false);
    refresh();
    assert(table == stock);
    state.set_enabled(true);
    activate(3,3,12);
    assert(saved.size() == 1 && ptr(109)[10] == 0 && ptr(113)[20] == 255);
    activate(3,3,20);
    assert(saved.size() == 2 && ptr(113)[20] == 20 && ptr(113)[10] == 30);
    activate(3,3,19);
    assert(saved.size() == 1 && ptr(113)[20] == 255);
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
    ptr(109)[0] = 109;
    assert(state.load_dynamic_spellbooks_json(R"({
        "spellbookHash":"fixture","spellbooks":[{"canonicalKey":"necromancer",
        "jobId":4,"branchId":3,"spells":[{"spellId":715,"name":"Raise Warrior","unlockLevel":10}]}]})"));
    assert(state.dynamic_spell_count() == 1);
    const auto necro = "active=1|soul=necromancer|level=75|replace_base=1|allowed=715";
    assert(!state.observe_ssdsb_frame(necro));
    state.clear_active_soul("zone");
    state.update_live_job_level(4,75);
    assert(state.observe_ssdsb_frame(necro));
    assert(state.all_dynamic_spells().empty());
    activate(4,3,75);
    assert(state.all_dynamic_spells().size() == 1);
    state.set_enabled(false);
    assert(state.all_dynamic_spells().empty());
    state.set_enabled(true);
    state.replace_visibility({grant(16,2,690,10), grant(3,1,109,10)});
    activate(16,2,75);
    assert(state.all_dynamic_spells().empty() && !state.dynamic_spellbook_active());
    assert(saved.count(690) && !state.is_dynamic_non_blu_spell_allowed(715));
    assert(!state.observe_ssdsb_frame(necro));
    activate(4,3,75);
    assert(state.observe_ssdsb_frame(necro));
    state.update_live_job_level(4,9);
    assert(!state.dynamic_spellbook_active() && !state.observe_ssdsb_frame(necro));
    activate(4,1,75);
    auto elemental = "active=1|soul=astromancer|level=75|replace_base=1|goe=0,0,0,0,1000,1000,0,0,0,0";
    assert(state.observe_ssdsb_frame(elemental));
    state.update_live_job_level(4,9);
    assert(!state.dynamic_spellbook_active());
    activate(4,2,75);
    assert(!state.observe_ssdsb_frame(elemental));
    activate(3,1,12);
    assert(!state.observe_ssdsb_frame(elemental));
    assert(state.decide_visibility(ActionKind::Spell,109) == VisibilityDecision::Show);
    assert(state.decide_visibility(ActionKind::Spell,144) == VisibilityDecision::Unmanaged);
    for (auto branch : {1,3}) {
        state.set_active_soul(1,4,static_cast<std::uint8_t>(branch),75,true,"packet_1ff",0);
        assert(state.observe_ssdsb_frame(branch == 1 ? elemental : necro));
        state.set_active_soul(0,4,0,75,false,"packet_1ff",1);
        assert(!state.dynamic_spellbook_active());
        assert(!state.observe_ssdsb_frame(necro) && !state.observe_ssdsb_frame(elemental));
        assert(!state.is_dynamic_non_blu_spell_allowed(715));
        assert(state.decide_visibility(ActionKind::Spell,144) == VisibilityDecision::Unmanaged);
    }
    state.reset_session();
    assert(!state.observe_ssdsb_frame("active=1|soul=necromancer|level=9|replace_base=1|allowed=715"));
    assert(state.observe_ssdsb_frame(necro));
    activate(3,1,10);
    assert(!state.dynamic_spellbook_active());
    assert(state.load_dynamic_spellbooks_json(R"({"spellbooks":[
        {"canonicalKey":"necromancer","jobId":4,"branchId":3,"spells":[{"spellId":715,"name":"Raise Wight"}]},
        {"canonicalKey":"crimsonduelist","jobId":5,"branchId":1,"spells":[
        {"spellId":625,"name":"Briar Mantle","unlockLevel":10,"iconSource":251},
        {"spellId":700,"name":"Wicked Thorn","unlockLevel":10},
        {"spellId":870,"name":"Final Withering","unlockLevel":72},
        {"spellId":755,"name":"Garden of Thorns","unlockLevel":75}]}]})"));
    activate(5,1,75);
    const auto thorns = "active=1|soul=crimsonduelist|level=75|replace_base=0|allowed=625,755,715";
    assert(state.observe_ssdsb_frame(thorns));
    assert(state.all_dynamic_spells().size() == 4);
    for (const auto& sp : state.all_dynamic_spells())
        if (sp.spell_id == 625) assert(sp.icon_source == 251);
    assert(state.decide_visibility(ActionKind::Spell, 54) == VisibilityDecision::Unmanaged);
    assert(state.decide_visibility(ActionKind::Spell, 715) == VisibilityDecision::Hide);
    assert(state.decide_visibility(ActionKind::Spell, 625) == VisibilityDecision::Show);
    assert(state.resolve_dynamic_spell_name("Briar Mantle", 2) == 625);
    assert(state.is_dynamic_non_blu_spell_allowed(755));
    const std::string prefix = "active=1|soul=crimsonduelist|replace_base=1|level=75|ranges=";
    const auto full = prefix + "625,627,630,635,639,649,676,691,700-714,750-755,857-862,865-870";
    assert(full.size() + 8 <= 149 && state.observe_ssdsb_frame(full));
    assert(state.resolve_dynamic_spell_name("Final Withering", 2) == 870);
    assert(state.is_dynamic_non_blu_spell_allowed(870));
    assert(state.decide_visibility(ActionKind::Spell, 715) == VisibilityDecision::Hide);
    assert(state.decide_visibility(ActionKind::Spell, 714) == VisibilityDecision::Hide);
    assert(state.decide_visibility(ActionKind::Spell, 54) == VisibilityDecision::Hide);
    for (auto bad : {"700-71", "700-714,", "714-700", "700-710,709", "865-896", "700|allowed=715"})
        assert(!state.observe_ssdsb_frame(prefix + bad));
    assert(state.resolve_dynamic_spell_name("Wicked Thorn", 2) == 700);
    state.update_live_job_level(5, 70);
    assert(state.is_dynamic_non_blu_spell_allowed(870));
    assert(!state.is_dynamic_non_blu_spell_allowed(755));
    assert(state.resolve_dynamic_spell_name("Final Withering", 2) == 870);
    state.update_live_job_level(5, 10);
    assert(state.decide_visibility(ActionKind::Spell, 755) == VisibilityDecision::Hide);
    assert(!state.is_dynamic_non_blu_spell_allowed(755));
    assert(!state.is_dynamic_non_blu_spell_allowed(870));
    assert(state.resolve_dynamic_spell_name("Wicked Thorn", 2) == 700);
    assert(state.resolve_dynamic_spell_name("Garden of Thorns", 2) == -2);
    activate(5,2,75);
    assert(!state.dynamic_spellbook_active() && !state.observe_ssdsb_frame(thorns));
    assert(state.decide_visibility(ActionKind::Spell, 625) == VisibilityDecision::Hide);
    std::vector<VisibilityRecord> grants;
    std::vector<ActionRecord> names;
    for (const auto& spell : chrysalis::catalog) {
        grants.push_back(grant(16, 3, spell.id, spell.level));
        ActionRecord action{};
        action.job = 16;
        action.branch = 3;
        action.kind = ActionKind::Spell;
        action.action_id = spell.id;
        action.name = spell.name;
        names.push_back(action);
    }
    grants.push_back(grant(16, 2, 690, 10));
    grants.push_back(grant(16, 1, 597, 10));
    grants.push_back(grant(3, 1, 109, 10));
    state.replace_visibility(grants);
    state.replace_actions(names);
    for (const auto& spell : chrysalis::catalog) {
        activate(16, 3, spell.level - 1);
        assert(!saved.count(spell.id) && !state.resolve_classic_spell_name(spell.name));
        activate(16, 3, spell.level);
        const auto* p = ptr(spell.id);
        assert(saved.count(spell.id) && state.resolve_classic_spell_name(spell.name) == spell.id);
        assert(p[10] == spell.mp && !p[11] && p[12] == spell.cast_quarters);
        assert(p[13] == std::min(255u, 4u * spell.recast_seconds));
        assert(p[46] == spell.level && !p[47]);
        for (int field : {68, 70, 71})
            assert(p[field] == (spell.id >= 658 ? 0 : stock[spell.id * 100 + field]));
        assert(p[72] == (spell.id == 690 ? 1 : stock[spell.id * 100 + 72]));
    }
    assert(ptr(517)[10] == 10 && ptr(517)[12] == 2 && ptr(517)[13] == 80);
    assert(ptr(690)[10] == 36 && ptr(690)[13] == 255 && !ptr(690)[70] && ptr(690)[72] == 1);
    assert(state.resolve_classic_spell_name("last instar") == 690);
    assert(resolve_menu_spell_name(state, "Last Instar", 6, true, table.data()) == 690);
    assert(resolve_menu_spell_name(state, "Last Instar", 0, false, table.data()) == 690);
    assert(!resolve_menu_spell_name(state, "Last Instar", 1, true, table.data()));
    assert(!resolve_menu_spell_name(state, "Last Instar", 6, true, nullptr));
    const auto free_cast = [&] { return (state.spell_menu_key() & EngineState::FreeCastReady) != 0; };
    for (const auto* invalid : {"", "00", "-1", "1s"}) {
        state.observe_ward_status("surge_rem=12");
        assert(free_cast());
        state.observe_ward_status(std::string("surge_rem=") + invalid);
        assert(!free_cast());
    }
    state.observe_ward_status("shell_rem=0;surge_rem=5;chitin_stacks=2");
    assert(free_cast());
    refresh();
    for (const auto& spell : chrysalis::catalog) {
        assert(!ptr(spell.id)[10] && !ptr(spell.id)[12]);
        assert(ptr(spell.id)[13] == std::min(255u, 4u * spell.recast_seconds));
    }
    state.observe_ward_status("surge_rem=0");
    refresh();
    assert(ptr(690)[10] == 36 && ptr(690)[12] == 3);
    state.observe_ward_status("surge_rem=6");
    activate(16, 2, 75);
    assert(saved.size() == 1 && ptr(690)[10] == 116 && ptr(690)[46] == 10);
    assert(!free_cast() && !state.resolve_classic_spell_name("Last Instar"));
    activate(16, 1, 75);
    assert(saved.size() == 1 && ptr(597)[10] == 6);
    activate(3, 1, 75);
    assert(ptr(109)[10] == 40);
    state.observe_ward_status("matins=1");
    state.clear_active_soul("zone");
    activate(3, 1, 75);
    assert(!free_cast());
    activate(16, 3, 75);
    state.observe_ward_status("surge_rem=5");
    state.update_live_job_level(16, 9);
    refresh();
    assert(table == stock && !free_cast());
    state.update_live_job_level(16, 75);
    assert(!free_cast());
    state.observe_ward_status("surge_rem=5");
    state.clear_active_soul("zone");
    activate(16, 3, 75);
    assert(ptr(517)[10] == 10);
    state.clear_actions();
    assert(!state.resolve_classic_spell_name("Rattle Fang"));

    MagicRow row{};
    prepare_soul_spell(row, grant(22,1,363,15), 15);
    assert(row[10] == 4);
    prepare_soul_spell(row, grant(22,1,364,55), 75);
    assert(row[10] == 22);
    std::cout << "Scoped spell resources and restoration passed\n";
}
