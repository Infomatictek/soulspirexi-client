// Compile with src/core/soulspire/state.cpp. Pass the Testing VanaCore
// soulspire_core/data directory to exercise the actual menu TSV payload.
#include "../src/core/soulspire/state.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace vanacore::soulspire;

namespace {
using Seat = std::pair<std::uint8_t, std::uint8_t>;
using Key = std::tuple<std::uint8_t, std::uint8_t, ActionKind, std::uint16_t>;
const std::map<std::string, Seat> seats = {
    {"scarletweaver", {5, 3}}, {"royaltactician", {5, 2}},
    {"trickster", {6, 1}}, {"bandit", {6, 2}}, {"phantom", {6, 3}},
    {"templar", {7, 1}}, {"oathbreaker", {7, 3}}, {"blackbelt", {2, 3}},
    {"commander", {1, 1}},
};

void require(bool valid, const std::string& why)
{
    if (!valid) throw std::runtime_error(why);
}

void read_table(const std::filesystem::path& path, const auto& visit)
{
    std::ifstream input(path);
    require(input.good(), "Cannot read " + path.string());
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        std::istringstream fields(line);
        std::string key, token, id, first, second;
        std::getline(fields, key, '\t');
        if (!seats.contains(key)) continue;
        std::getline(fields, token, '\t');
        std::getline(fields, id, '\t');
        std::getline(fields, first, '\t');
        std::getline(fields, second, '\t');
        const auto [job, branch] = seats.at(key);
        const auto number = std::stoul(id);
        require(number < 2048 && !first.empty() && !second.empty(), "Invalid row " + line);
        const auto kind = token == "spell" ? ActionKind::Spell :
                          number < 512 ? ActionKind::WeaponSkill : ActionKind::Ability;
        require(token == "spell" || (token == "weaponskill" && number < 512) ||
                (token == "ability" && number >= 512), "Wrong client ID space " + line);
        visit(Key{job, branch, kind, static_cast<std::uint16_t>(number)}, first, second);
    }
}
}

int main(int argc, char** argv)
try {
    require(argc == 2, "Usage: eight_actions <soulspire_core/data>");
    const std::filesystem::path dir(argv[1]);
    std::vector<ActionRecord> actions;
    std::vector<VisibilityRecord> rules;
    std::map<Key, std::string> titles;
    std::map<Key, unsigned> levels;
    read_table(dir / "soul_actions.tsv", [&](const Key& key, const auto& title, const auto& help) {
        ActionRecord action{};
        std::tie(action.job, action.branch, action.kind, action.action_id) = key;
        action.name = title;
        action.description = help;
        require(titles.emplace(key, title).second, "Duplicate action " + title);
        actions.push_back(action);
    });
    read_table(dir / "visibility.tsv", [&](const Key& key, const auto& level, const auto& rule) {
        auto [job, branch, kind, id] = key;
        const auto unlock = static_cast<std::uint8_t>(std::stoul(level));
        require(rule == "unlock" && levels.emplace(key, unlock).second, "Invalid visibility row");
        rules.push_back({job, branch, kind, id, unlock, VisibilityRuleAction::Show});
    });
    EngineState state;
    state.set_enabled(true);
    require(state.replace_actions(actions) == actions.size(), "Action rows dropped by native loader");
    require(state.replace_visibility(rules) == rules.size(), "Visibility rows dropped by native loader");
    std::array<unsigned, 4> counts{};
    unsigned control = 0;
    for (const auto& row : actions) {
        const Key key{row.job, row.branch, row.kind, row.action_id};
        require(levels.contains(key), "Missing unlock for " + row.name);
        const unsigned level = kit_unlock(levels.at(key));
        require(level >= 10 && level <= 75, "Bad unlock for " + row.name);
        const auto check = [&](bool flag) { require(flag, "Menu mismatch for " + row.name); };
        state.set_active_soul(1, row.job, row.branch, static_cast<std::uint8_t>(level - 1), true, "matrix", 1);
        check(state.decide_visibility(row.kind, row.action_id) == VisibilityDecision::Hide);
        state.update_live_job_level(row.job, static_cast<std::uint8_t>(level));
        check(state.decide_visibility(row.kind, row.action_id) == VisibilityDecision::Show);
        ActionRecord label;
        check(state.lookup_action(row.kind, row.action_id, label));
        check(label.name == row.name && label.description == row.description);
        if (row.job == 1) {
            ++control;
        } else {
            check(compact_action_row_name(label.name, 16) == row.name);
            if (row.kind == ActionKind::Spell) {
                check(state.resolve_classic_spell_name(row.name) == row.action_id);
                ++counts[0];
            } else if (row.kind == ActionKind::WeaponSkill) {
                ++counts[1];
            } else {
                ++counts[row.action_id >= 1536 ? 3 : 2];
            }
        }
    }
    require(counts == std::array<unsigned, 4>{82, 56, 59, 65}, "Unexpected action count");
    require(control > 0, "Missing Commander control");
    unsigned lookups = 0;
    for (const auto& [key, seat] : seats) {
        const auto [job, branch] = seat;
        state.set_active_soul(1, job, branch, 75, true, "matrix", 1);
        const Key mastery{job, branch, ActionKind::Ability, 1536 + 250};
        const bool eligible = key == "scarletweaver" || key == "bandit" || key == "blackbelt";
        require(titles.contains(mastery) == eligible && levels.contains(mastery) == eligible,
                "Wrong Soul Mastery assignment on " + key);
        if (eligible) {
            require(titles.at(mastery) == "Soul Mastery" && levels.at(mastery) == 10,
                    "Incorrect Soul Mastery name or level on " + key);
        }
        for (std::uint16_t id = 1536 + 238; id <= 1536 + 250; ++id) {
            ++lookups;
            const Key identity{job, branch, ActionKind::Ability, id};
            ActionRecord result;
            const bool visible = state.lookup_action(ActionKind::Ability, id, result);
            require(visible == titles.contains(identity), "Trait leaked on " + key);
            if (visible) require(result.name == titles.at(identity), "Incorrect trait on " + key);
        }
    }
    state.clear_active_soul("zone");
    ActionRecord stale;
    require(!state.lookup_action(ActionKind::Ability, 1774, stale), "Stale trait after zone");
    require(!state.lookup_action(ActionKind::Ability, 1786, stale), "Stale Soul Mastery after zone");
    std::cout << "82 spells, 56 weapon skills, 59 ability choices, 65 traits and " << control
              << " Commander control rows passed. All " << lookups << " scoped custom trait lookups passed.\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
