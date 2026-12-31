#pragma once

#include "../soulspire/item_pages.hpp"
#include "../soulspire/mastery.hpp"
#include "../soulspire/packets.hpp"
#include "../soulspire/state.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace vanacore::soulspire::mastery_test_detail {

using KitBonuses = std::array<std::pair<unsigned, unsigned>, 4>;
using SpellPowers = std::array<std::pair<unsigned, unsigned>, 9>;

inline constexpr KitBonuses kLv75Kits = {{
    {166, 348},  // berserker
    {410, 1090}, // blackbelt
    {168, 260},  // scarletweaver
    {354, 1180}, // bandit
}};

inline constexpr KitBonuses kLv30Kits = {{
    {116, 280},
    {96, 277},
    {90, 112},
    {78, 300},
}};

inline constexpr SpellPowers kZeroSpells{};

struct SsmaCsvFields {
    unsigned level = 0;
    unsigned branch = 0;
    KitBonuses kits{};
    unsigned main_id = 0;
    unsigned sub_id = 0;
    unsigned main_dmg = 0;
    unsigned sub_dmg = 0;
    unsigned eligible = 0;
    unsigned fist_dmg = 0;
    unsigned reserved = 0;
    SpellPowers spells{};
};

inline void emit_item(EngineState& st, std::uint8_t bag, std::uint8_t slot, std::uint16_t item_id,
                      std::uint32_t qty, std::uint8_t status, std::uint64_t ts)
{
    std::uint8_t pkt[44]{};
    std::memcpy(pkt + 4, &qty, sizeof(qty));
    std::memcpy(pkt + 0x0C, &item_id, sizeof(item_id));
    pkt[0x0E] = bag;
    pkt[0x0F] = slot;
    pkt[0x10] = status;
    packets::on_incoming(st, 0x020u, pkt, sizeof(pkt), ts);
}

inline void emit_equip(EngineState& st, std::uint8_t equip_slot, std::uint8_t bag, std::uint8_t inv_slot,
                       std::uint64_t ts)
{
    std::uint8_t pkt[8]{};
    pkt[4] = inv_slot;
    pkt[5] = equip_slot;
    pkt[6] = bag;
    packets::on_incoming(st, 0x050u, pkt, sizeof(pkt), ts);
}

inline std::vector<std::uint8_t> make_ssma_packet(
    std::uint8_t ver,
    std::uint8_t unlocked,
    std::uint8_t job,
    std::string_view key,
    std::string_view csv,
    bool pad4 = true)
{
    const std::size_t raw = 16u + key.size() + csv.size();
    const std::size_t len = pad4 ? ((raw + 3u) & ~std::size_t(3u)) : raw;
    std::vector<std::uint8_t> pkt(len, 0u);
    if (pkt.size() < raw)
        return pkt;
    pkt[4] = 'S';
    pkt[5] = 'S';
    pkt[6] = 'M';
    pkt[7] = 'A';
    pkt[8] = ver;
    pkt[9] = unlocked;
    pkt[10] = job;
    pkt[11] = static_cast<std::uint8_t>(key.size());
    pkt[12] = static_cast<std::uint8_t>(csv.size() & 0xFFu);
    pkt[13] = static_cast<std::uint8_t>((csv.size() >> 8) & 0xFFu);
    for (std::size_t i = 0; i < key.size(); ++i)
        pkt[16u + i] = static_cast<std::uint8_t>(key[i]);
    for (std::size_t i = 0; i < csv.size(); ++i)
        pkt[16u + key.size() + i] = static_cast<std::uint8_t>(csv[i]);
    return pkt;
}

inline std::string make_csv(const SsmaCsvFields& f)
{
    std::string s = std::to_string(f.level) + "," + std::to_string(f.branch);
    for (const auto& [m, w] : f.kits)
        s += "," + std::to_string(m) + "," + std::to_string(w);
    s += "," + std::to_string(f.main_id) + "," + std::to_string(f.sub_id);
    s += "," + std::to_string(f.main_dmg) + "," + std::to_string(f.sub_dmg);
    s += "," + std::to_string(f.eligible) + "," + std::to_string(f.fist_dmg) + "," + std::to_string(f.reserved);
    for (const auto& [r, t] : f.spells)
        s += "," + std::to_string(r) + "," + std::to_string(t);
    return s;
}

inline bool preview_lines_fit(std::string_view text)
{
    if (text.empty())
        return false;
    std::size_t count = 0;
    for (std::string_view rest = text; !rest.empty();) {
        const std::size_t nl = rest.find('\n');
        const std::string_view line = rest.substr(0, nl);
        if (line.empty() || line.size() > mastery::kPreviewLineMax)
            return false;
        for (unsigned char c : line) {
            if (c < 32u || c > 126u)
                return false;
        }
        ++count;
        if (nl == std::string_view::npos)
            break;
        rest.remove_prefix(nl + 1u);
        if (rest.empty())
            return false; // trailing newline
    }
    return count >= 1u && count <= 4u;
}

inline item_pages::Page get_mastery_page(std::uint16_t id, std::string_view soul)
{
    for (const auto& p : item_pages::lookup(id))
        if (soul == p.soul)
            return p;
    return {};
}

// 1. Parser robustness and strict rejection of malformed frames.
inline void check_mastery_parser()
{
    EngineState st;
    st.set_enabled(true);
    const std::string valid_csv = make_csv({
        .level = 75, .branch = 2, .kits = kLv75Kits,
        .main_id = 16704, .sub_id = 16705, .main_dmg = 96, .sub_dmg = 88,
        .eligible = 1, .fist_dmg = 0, .reserved = 0, .spells = kZeroSpells
    });
    const auto good_padded = make_ssma_packet(1, 1, 1, "berserker", valid_csv, true);
    const auto good_exact = make_ssma_packet(1, 1, 1, "berserker", valid_csv, false);

    packets::on_incoming(st, 0x1FC, good_padded.data(), good_padded.size(), 1000);
    auto snap = st.mastery_snapshot();
    ::check(snap.valid && snap.unlocked && snap.job == 1 && snap.branch == 2 && snap.effective_level == 75 &&
            snap.soul_key == "berserker" && snap.kits[0].melee == 166 && snap.kits[0].ws == 348 &&
            snap.kits[1].melee == 410 && snap.kits[1].ws == 1090 &&
            snap.kits[2].melee == 168 && snap.kits[2].ws == 260 &&
            snap.kits[3].melee == 354 && snap.kits[3].ws == 1180 &&
            snap.main_item_id == 16704 && snap.sub_item_id == 16705 &&
            snap.main_weapon_dmg == 96 && snap.sub_weapon_dmg == 88 &&
            snap.active_kit_eligible && snap.natural_fist_dmg == 0 && snap.updated_ms == 1000,
            "0x1FC SSMA parses padded 35-field CSV accurately");

    packets::on_incoming(st, 0x1FC, good_exact.data(), good_exact.size(), 2000);
    ::check(st.mastery_snapshot().valid && st.mastery_snapshot().updated_ms == 2000,
            "0x1FC SSMA accepts unpadded exact-length CSV frames");

    // Explicit clear via empty CSV.
    const auto empty_csv = make_ssma_packet(1, 0, 1, "", "", true);
    packets::on_incoming(st, 0x1FC, empty_csv.data(), empty_csv.size(), 2500);
    ::check(!st.mastery_snapshot().valid, "0x1FC SSMA with empty CSV clears cached mastery state");

    // Malformed frames must be rejected and clear stale state (fail-closed).
    auto expect_reject = [&](const std::vector<std::uint8_t>& bad, const char* label) {
        packets::on_incoming(st, 0x1FC, good_padded.data(), good_padded.size(), 3000);
        packets::on_incoming(st, 0x1FC, bad.data(), bad.size(), 3100);
        ::check(!st.mastery_snapshot().valid, label);
    };

    expect_reject(make_ssma_packet(2, 1, 1, "berserker", valid_csv), "SSMA rejects unsupported version");
    expect_reject(make_ssma_packet(1, 2, 1, "berserker", valid_csv), "SSMA rejects invalid unlocked flag");
    expect_reject(make_ssma_packet(1, 1, 23, "berserker", valid_csv), "SSMA rejects out-of-range job");
    expect_reject(make_ssma_packet(1, 1, 1, "bad key!", valid_csv), "SSMA rejects invalid key characters");
    expect_reject(make_ssma_packet(1, 1, 2, "berserker", valid_csv), "SSMA rejects mismatched job for known mastery key");
    expect_reject(make_ssma_packet(1, 1, 1, "", valid_csv), "SSMA rejects unlocked frame with empty key");
    expect_reject(make_ssma_packet(1, 1, 1, "berserker", valid_csv + ",0"), "SSMA rejects 36-field CSV");
    expect_reject(make_ssma_packet(1, 1, 1, "berserker", valid_csv + ","), "SSMA rejects trailing comma");
    expect_reject(make_ssma_packet(1, 1, 1, "berserker", "75,2,166,348"), "SSMA rejects truncated 4-field CSV");
    expect_reject(make_ssma_packet(1, 1, 1, "berserker",
        make_csv({.level = 0, .branch = 2, .kits = kLv75Kits})), "SSMA rejects level 0");
    expect_reject(make_ssma_packet(1, 1, 1, "berserker",
        make_csv({.level = 75, .branch = 2, .kits = kLv75Kits, .eligible = 2})), "SSMA rejects eligible > 1");
    SpellPowers bad_spells{};
    bad_spells[0] = {500, 400}; // total < raw
    expect_reject(make_ssma_packet(1, 1, 5, "scarletweaver",
        make_csv({.level = 75, .branch = 3, .kits = kLv75Kits, .main_id = 16535, .main_dmg = 6,
                  .eligible = 1, .spells = bad_spells})), "SSMA rejects spell total < raw");

    expect_reject(make_ssma_packet(1, 1, 1, "commander", valid_csv),
                  "Berserker branch rejects an unrelated key even without a registry");
    for (const auto n : {8u, 12u, 15u}) {
        auto short_header = good_exact;
        short_header.resize(n);
        expect_reject(short_header, "Recognizable truncated SSMA clears cached data");
    }
    auto truncated = good_exact;
    if (!truncated.empty())
        truncated.pop_back();
    expect_reject(truncated, "SSMA rejects packet shorter than declared CSV length");
}

// 2. Independent 10s refresh freshness, zone reset, level/job/key and gear validation.
inline void check_mastery_freshness_and_validation()
{
    EngineState st;
    st.set_enabled(true);
    const char* ident_json = R"json({
        "registryHash": "mtest1",
        "souls": [
            {"jobId": 1, "branchId": 1, "key": "commander", "name": "Commander", "abbr": "CDR"},
            {"jobId": 1, "branchId": 2, "key": "berserker", "name": "Berserker", "abbr": "BRZ"},
            {"jobId": 2, "branchId": 3, "key": "blackbelt", "name": "Wayfarer", "abbr": "WAY"},
            {"jobId": 4, "branchId": 1, "key": "astromancer", "name": "Goetist", "abbr": "GOE"},
            {"jobId": 5, "branchId": 3, "key": "scarletweaver", "name": "Conflux", "abbr": "CFL"},
            {"jobId": 6, "branchId": 2, "key": "bandit", "name": "Opportunist", "abbr": "OPT"}
        ]
    })json";
    ::check(st.load_identities_json(ident_json, "unit"), "Mastery test loads Soul identities");
    st.set_active_soul(1001, 1, 2, 75, true, "test", 1000);

    // Equip Great Axe 16704 in Main (bag 0 slot 5) and 16705 in Sub (bag 0 slot 6).
    emit_item(st, 0, 5, 16704, 1, 5, 1001);
    emit_item(st, 0, 6, 16705, 1, 5, 1002);
    emit_equip(st, 0, 0, 5, 1003);
    emit_equip(st, 1, 0, 6, 1004);

    const std::string csv = make_csv({
        .level = 75, .branch = 2, .kits = kLv75Kits,
        .main_id = 16704, .sub_id = 16705, .main_dmg = 96, .sub_dmg = 88, .eligible = 1
    });
    const auto pkt = make_ssma_packet(1, 1, 1, "berserker", csv);
    packets::on_incoming(st, 0x1FC, pkt.data(), pkt.size(), 10000);

    auto val = st.validate_mastery(20000);
    ::check(val.level_job_valid && val.gear_valid, "SSMA valid across normal 10s refresh interval");
    val = st.validate_mastery(10000 + mastery::kFreshnessMs);
    ::check(val.level_job_valid && val.gear_valid, "SSMA valid at freshness boundary");
    val = st.validate_mastery(9999);
    ::check(!val.level_job_valid && !val.gear_valid, "SSMA rejects backwards timestamp");

    // SSHD/OXHD must NOT refresh SSMA's independent freshness clock.
    std::vector<std::uint8_t> sshd(28, 0u);
    std::memcpy(sshd.data() + 4, "SSHD", 4);
    sshd[8] = 1; sshd[9] = 1; sshd[10] = 1; sshd[11] = 9;
    std::memcpy(sshd.data() + 16, "berserker", 9);
    packets::on_incoming(st, 0x1FC, sshd.data(), sshd.size(), 10000 + mastery::kFreshnessMs - 1000);
    val = st.validate_mastery(10000 + mastery::kFreshnessMs + 1);
    ::check(!val.level_job_valid && !val.gear_valid, "SSMA expires independently even when SSHD keeps arriving");

    // Independent SSMA refresh restores validity.
    packets::on_incoming(st, 0x1FC, pkt.data(), pkt.size(), 40000);
    val = st.validate_mastery(45000);
    ::check(val.level_job_valid && val.gear_valid, "Fresh SSMA refresh restores validity");

    // Swapping Main weapon via 0x050 immediately invalidates gear_valid while preserving level_job_valid.
    emit_item(st, 0, 7, 16706, 1, 0, 45100);
    emit_equip(st, 0, 0, 7, 45200);
    val = st.validate_mastery(45300);
    ::check(val.level_job_valid && !val.gear_valid, "Weapon swap immediately marks SSMA gear stale until resync");

    // Unresolved pending 0x050 (before 0x020 arrives for slot 15) keeps gear_valid false.
    emit_equip(st, 0, 0, 15, 45310);
    ::check(st.validate_mastery(45320).level_job_valid && !st.validate_mastery(45320).gear_valid,
            "Pending 0x050 without resolved 0x020 item keeps gear validation fail-closed");

    // 0x04F clear confirms empty Main/Sub (e.g. bare-fisted Wayfarer).
    std::uint8_t clear_eq[8]{};
    packets::on_incoming(st, 0x04F, clear_eq, sizeof(clear_eq), 45330);
    const auto bare_pkt = make_ssma_packet(1, 1, 1, "berserker",
        make_csv({.level = 75, .branch = 2, .kits = kLv75Kits}));
    packets::on_incoming(st, 0x1FC, bare_pkt.data(), bare_pkt.size(), 45340);
    ::check(st.validate_mastery(45350).gear_valid, "0x04F empty equipment matches SSMA main=0, sub=0");

    // Level change immediately invalidates level_job_valid.
    st.update_live_job_level(1, 30);
    val = st.validate_mastery(45400);
    ::check(!val.level_job_valid && !val.gear_valid, "Level change immediately invalidates stale-level SSMA");

    // Job change invalidates SSMA.
    st.update_live_job_level(1, 75);
    st.update_live_job_level(2, 75);
    val = st.validate_mastery(45500);
    ::check(!val.level_job_valid && !val.gear_valid, "Job change immediately invalidates stale-job SSMA");

    // Soul change (Berserker -> Commander) invalidates SSMA.
    st.set_active_soul(1001, 1, 1, 75, true, "test", 45600);
    val = st.validate_mastery(45700);
    ::check(!val.level_job_valid && !val.gear_valid, "Switching Soul branch immediately invalidates old SSMA");

    // Zone-out and Zone-in clear mastery snapshot completely.
    st.set_active_soul(1001, 1, 2, 75, true, "test", 46000);
    packets::on_incoming(st, 0x1FC, pkt.data(), pkt.size(), 46100);
    ::check(st.mastery_snapshot().valid, "SSMA populated before zone-out");
    std::uint8_t zone_pkt[8]{};
    packets::on_incoming(st, 0x00B, zone_pkt, sizeof(zone_pkt), 46200);
    ::check(!st.mastery_snapshot().valid && !st.validate_mastery(46200).level_job_valid,
            "Zone-out (0x00B) clears cached mastery state");
    packets::on_incoming(st, 0x1FC, pkt.data(), pkt.size(), 46300);
    packets::on_incoming(st, 0x00A, zone_pkt, sizeof(zone_pkt), 46400);
    ::check(!st.mastery_snapshot().valid, "Zone-in (0x00A) clears cached mastery state");
}

// 3a. Per-Soul item preview panel: fallbacks, Berserker equipped/unequipped, cross-Soul and Soul clear.
inline void check_mastery_preview_berserker_and_cross_soul(EngineState& st)
{
    st.set_active_soul(1001, 1, 2, 75, true, "test", 100);

    const auto gaxe_main = get_mastery_page(16704, "Berserker");   // dmg 19
    const auto gaxe_sub = get_mastery_page(16705, "Berserker");    // dmg 30
    const auto waist_brz = get_mastery_page(10828, "Berserker");   // non-weapon, dmg -1
    const auto fists_way = get_mastery_page(16385, "Wayfarer");    // dmg 1
    const auto sword_cfl = get_mastery_page(16535, "Conflux");     // dmg 6
    const auto staff_pen = get_mastery_page(17594, "Penitent");    // non-mastery Soul, dmg -1

    // Non-mastery and non-weapon pages produce no extra lines.
    ::check(st.format_mastery_item_preview(waist_brz, {10828, 0, 1}, 200).empty() &&
            st.format_mastery_item_preview(staff_pen, {17594, 0, 2}, 200).empty(),
            "Non-weapon and non-mastery pages leave existing previews untouched");

    // Missing SSMA fallback.
    const auto syncing = st.format_mastery_item_preview(gaxe_main, {16704, 0, 5}, 200);
    ::check(syncing.find("syncing") != std::string::npos && preview_lines_fit(syncing),
            "Missing SSMA shows clean syncing fallback within 34-char panel width");

    // Below Lv.10 fallback.
    st.update_live_job_level(1, 9);
    const auto lv9_msg = st.format_mastery_item_preview(gaxe_main, {16704, 0, 5}, 250);
    ::check(lv9_msg.find("Lv.10") != std::string::npos && preview_lines_fit(lv9_msg),
            "Below Lv.10 shows unlock fallback cleanly");
    st.update_live_job_level(1, 75);

    // Berserker with two Great Axes equipped (16704 in Main slot 5, 16705 in Sub slot 6) + unequipped copy of 16704 in slot 12.
    emit_item(st, 0, 5, 16704, 1, 5, 300);
    emit_item(st, 0, 6, 16705, 1, 5, 301);
    emit_item(st, 0, 12, 16704, 1, 0, 302);
    emit_equip(st, 0, 0, 5, 303);
    emit_equip(st, 1, 0, 6, 304);

    const auto brz_pkt = make_ssma_packet(1, 1, 1, "berserker", make_csv({
        .level = 75, .branch = 2, .kits = kLv75Kits,
        .main_id = 16704, .sub_id = 16705, .main_dmg = 96, .sub_dmg = 88,
        .eligible = 1, .fist_dmg = 3
    }));
    packets::on_incoming(st, 0x1FC, brz_pkt.data(), brz_pkt.size(), 400);

    const auto eq_main = st.format_mastery_item_preview(gaxe_main, {16704, 0, 5}, 500);
    ::check(eq_main.find("Equipped (Main) - Active Lv.75") != std::string::npos &&
            eq_main.find("Melee: 96 + 166 = 262 base") != std::string::npos &&
            eq_main.find("WS alt: 96 + 348 = 444 base") != std::string::npos &&
            preview_lines_fit(eq_main),
            "Equipped Berserker Main shows server weapon DMG + mastery = base and WS alt");

    const auto eq_sub = st.format_mastery_item_preview(gaxe_sub, {16705, 0, 6}, 500);
    ::check(eq_sub.find("Equipped (Sub) - Active Lv.75") != std::string::npos &&
            eq_sub.find("Melee: 88 + 166 = 254 base") != std::string::npos &&
            eq_sub.find("WS uses Main (+348 alt)") != std::string::npos &&
            preview_lines_fit(eq_sub),
            "Equipped Berserker Sub shows offhand DMG + mastery and Main-hand WS note");

    // Duplicate unequipped copy of same item ID 16704 in inventory slot 12 and shop (index 0) must show Preview!
    const auto copy_prev = st.format_mastery_item_preview(gaxe_main, {16704, 0, 12}, 500);
    const auto shop_prev = st.format_mastery_item_preview(gaxe_main, {16704, 0, 0}, 500);
    ::check(copy_prev.find("Preview (not equipped) Lv.75") != std::string::npos &&
            copy_prev.find("Melee: 19 + 166 = 185 base") != std::string::npos &&
            copy_prev.find("WS alt: 19 + 348 = 367 base") != std::string::npos &&
            shop_prev == copy_prev && preview_lines_fit(copy_prev),
            "Unequipped duplicate and shop item show Preview using page base DMG");

    // Cross-Soul preview while on Berserker: inspect Sword (Conflux), Dagger (Opportunist), H2H (Wayfarer, WAR fist=3).
    const auto cfl_prev = st.format_mastery_item_preview(sword_cfl, {16535, 0, 0}, 500);
    ::check(cfl_prev.find("Preview (other Soul) Lv.75") != std::string::npos &&
            cfl_prev.find("Melee: 6 + 168 = 174 base") != std::string::npos &&
            cfl_prev.find("WS alt: 6 + 260 = 266 base") != std::string::npos &&
            preview_lines_fit(cfl_prev),
            "Cross-Soul Conflux preview shows Sword DMG + mastery = base and WS alt");

    const auto way_prev_nofist = st.format_mastery_item_preview(fists_way, {16385, 0, 0}, 500);
    ::check(way_prev_nofist.find("Preview (other Soul) Lv.75") != std::string::npos &&
            way_prev_nofist.find("Melee: +410 (+item 1 + fist)") != std::string::npos &&
            way_prev_nofist.find("WS alt: +1090 (+item 1 + fist)") != std::string::npos &&
            preview_lines_fit(way_prev_nofist),
            "Wayfarer preview never borrows fist damage from Warrior");

    st.clear_active_soul("lua_clear");
    ::check(!st.mastery_snapshot().valid && !st.validate_mastery(550).level_job_valid &&
            st.format_mastery_item_preview(gaxe_main, {16704, 0, 5}, 550).find("Active") == std::string::npos,
            "Explicit Soul clear immediately invalidates equipped mastery");

    st.set_active_soul(1001, 2, 1, 75, true, "test", 570);
    const auto monk = make_ssma_packet(1, 1, 2, "sensei", make_csv({
        .level = 75, .branch = 1, .kits = kLv75Kits,
        .main_id = 16704, .sub_id = 16705, .main_dmg = 96, .sub_dmg = 88,
        .eligible = 0, .fist_dmg = 33
    }));
    packets::on_incoming(st, 0x1FC, monk.data(), monk.size(), 580);
    const auto same_job = st.format_mastery_item_preview(fists_way, {16385, 0, 0}, 590);
    ::check(same_job.find("Preview (other Soul)") == 0 &&
            same_job.find("Melee: 34 + 410 = 444 base") != std::string::npos,
            "A comparison on the same Monk job can include the player's fist damage");
}

// 3b. Per-Soul item preview panel: Wayfarer fist/negative ratings, Opportunist inactive kit, higher-level preview.
inline void check_mastery_preview_wayfarer_opportunist_and_level(EngineState& st)
{
    const auto fists_way = get_mastery_page(16385, "Wayfarer");     // dmg 1
    const auto dagger_opt = get_mastery_page(16448, "Opportunist"); // dmg 3
    const item_pages::Page neg_page{21520, "Wayfarer", 10, "Main", "Use fists with an empty Sub.", -2};

    // Wayfarer with natural fist DMG = 33 (preview and equipped).
    st.set_active_soul(1001, 2, 3, 75, true, "test", 600);
    emit_item(st, 0, 8, 16385, 1, 5, 601);
    emit_equip(st, 0, 0, 8, 602);
    emit_equip(st, 1, 0, 0, 603);
    const auto way_pkt = make_ssma_packet(1, 1, 2, "blackbelt", make_csv({
        .level = 75, .branch = 3, .kits = kLv75Kits,
        .main_id = 16385, .main_dmg = 1, .eligible = 1, .fist_dmg = 33
    }));
    packets::on_incoming(st, 0x1FC, way_pkt.data(), way_pkt.size(), 650);

    const auto negative = st.format_mastery_item_preview(neg_page, {21520, 0, 3}, 700);
    ::check(negative.find("Melee +410") != std::string::npos && preview_lines_fit(negative),
            "Negative item ratings show mastery points without unsigned wrap");
    const auto way_eq = st.format_mastery_item_preview(fists_way, {16385, 0, 8}, 700);
    const auto way_un = st.format_mastery_item_preview(fists_way, {16385, 0, 0}, 700);
    ::check(way_eq.find("Equipped (Main) - Active Lv.75") != std::string::npos &&
            way_eq.find("Melee: 34 + 410 = 444 base") != std::string::npos &&
            way_eq.find("WS alt: 34 + 1090 = 1124 base") != std::string::npos &&
            way_un.find("Preview (not equipped) Lv.75") != std::string::npos &&
            way_un.find("Melee: 34 + 410 = 444 base") != std::string::npos &&
            preview_lines_fit(way_eq) && preview_lines_fit(way_un),
            "Wayfarer equipped and preview combine natural fist DMG with weapon DMG");

    emit_item(st, 0, 10, 21520, 1, 5, 710);
    emit_equip(st, 0, 0, 10, 720);
    ::check(st.format_mastery_item_preview(neg_page, {21520, 0, 10}, 725).find("Syncing gear") == 0,
            "Negative ratings respect gear resync");
    for (unsigned ready : {0u, 1u}) {
        const auto pkt = make_ssma_packet(1, 1, 2, "blackbelt", make_csv({
            .level = 75, .branch = 3, .kits = kLv75Kits,
            .main_id = 21520, .main_dmg = 65534, .eligible = ready, .fist_dmg = 33
        }));
        packets::on_incoming(st, 0x1FC, pkt.data(), pkt.size(), 730 + ready);
        const auto help = st.format_mastery_item_preview(neg_page, {21520, 0, 10}, 740);
        ::check(help.find(ready ? "Equipped (Main) - Active" : "Equipped (Main) - Inactive") == 0 &&
                help.find("65534") == std::string::npos && preview_lines_fit(help),
                "Negative ratings show equipped eligibility and never wrap");
    }

    // Opportunist equipped with only 1 dagger (inactive kit!).
    st.set_active_soul(1001, 6, 2, 75, true, "test", 800);
    emit_item(st, 0, 9, 16448, 1, 5, 801);
    emit_equip(st, 0, 0, 9, 802);
    emit_equip(st, 1, 0, 0, 803);
    const auto opt_inact_pkt = make_ssma_packet(1, 1, 6, "bandit", make_csv({
        .level = 75, .branch = 2, .kits = kLv75Kits,
        .main_id = 16448, .main_dmg = 3, .eligible = 0
    }));
    packets::on_incoming(st, 0x1FC, opt_inact_pkt.data(), opt_inact_pkt.size(), 850);

    const auto opt_inact = st.format_mastery_item_preview(dagger_opt, {16448, 0, 9}, 900);
    ::check(opt_inact.find("Equipped (Main) - Inactive") != std::string::npos &&
            opt_inact.find("If active: 3 + 354 = 357") != std::string::npos &&
            opt_inact.find("WS alt: 3 + 1180 = 1183") != std::string::npos &&
            preview_lines_fit(opt_inact),
            "Equipped Opportunist with missing offhand clearly shows Inactive and potential base");

    // High-level item previewed at Lv.30.
    st.set_active_soul(1001, 1, 2, 30, true, "test", 950);
    const auto lv30_pkt = make_ssma_packet(1, 1, 1, "berserker", make_csv({
        .level = 30, .branch = 2, .kits = kLv30Kits,
        .main_id = 16448, .main_dmg = 3, .eligible = 0
    }));
    packets::on_incoming(st, 0x1FC, lv30_pkt.data(), lv30_pkt.size(), 960);
    const auto hi_gaxe = get_mastery_page(16706, "Berserker"); // Lv.34
    const auto lv30_prev = st.format_mastery_item_preview(hi_gaxe, {16706, 0, 0}, 970);
    ::check(lv30_prev.find("Preview at Lv.30 (item Lv.34)") != std::string::npos &&
            preview_lines_fit(lv30_prev),
            "Higher-level weapon preview notes current effective level vs item level");
}

// 4a. Non-mastery Souls untouched; Conflux trait #250 and native spell help (active, syncing, unequipped, zero pairs).
inline void check_mastery_conflux_trait_and_spells(EngineState& st)
{
    // Non-mastery Soul (Commander WAR branch 1): trait #250 & spell help untouched.
    st.set_active_soul(2001, 1, 1, 75, true, "test", 100);
    ::check(!st.has_active_mastery_soul() &&
            st.format_mastery_trait_help(200, "Base text", 120).empty() &&
            st.format_mastery_spell_help(144, 200, "Fire", 120).empty(),
            "Non-mastery Souls do not receive mastery trait or spell help overrides");

    // Conflux (scarletweaver, job=5, branch=3): 4 spell groups verified against eight_rdm_conflux.lua.
    st.set_active_soul(2001, 5, 3, 75, true, "test", 300);
    ::check(st.has_active_mastery_soul(), "Conflux Lv.75 recognized as mastery Soul");
    emit_item(st, 0, 4, 16535, 1, 5, 301);
    emit_equip(st, 0, 0, 4, 302);
    emit_equip(st, 1, 0, 0, 303);

    SpellPowers cfl_spells{};
    cfl_spells[0] = {250, 915};  // {144,149,154,159,164,169} (100%: +665)
    cfl_spells[1] = {412, 1510}; // {145} Scarlet Spindle (165%)
    cfl_spells[2] = {512, 1875}; // {165} Violet Shuttle (205%)
    cfl_spells[3] = {687, 2516}; // {156} Tempest Loom (275%)
    const auto cfl_pkt = make_ssma_packet(1, 1, 5, "scarletweaver", make_csv({
        .level = 75, .branch = 3, .kits = kLv75Kits,
        .main_id = 16535, .main_dmg = 6, .eligible = 1, .spells = cfl_spells
    }));
    packets::on_incoming(st, 0x1FC, cfl_pkt.data(), cfl_pkt.size(), 400);

    const auto cfl_trait = st.format_mastery_trait_help(500, "", 120);
    ::check(cfl_trait.find("Sword mastery Lv.75") != std::string::npos &&
            cfl_trait.find("+168 melee, +260 WS DMG, +665 stitch power. Active.") != std::string::npos &&
            cfl_trait.size() <= 120,
            "Trait #250 help shows Conflux active melee, WS and stitch spell mastery");

    // All 6 tier-1 Conflux stitches use pair 0.
    for (std::uint16_t sid : {144u, 149u, 154u, 159u, 164u, 169u}) {
        const auto h = st.format_mastery_spell_help(sid, 500,
            "Deal Fire damage. Leave an imprint or complete the waiting pair.", 120);
        ::check(h.find("Power 250 + 665 = 915.") != std::string::npos && h.size() <= 120,
                "Conflux tier-1 stitch spell help shows raw + bonus = total");
    }
    // Scarlet Spindle (91-char description) must still preserve full power clause within 120 chars.
    ::check(st.format_mastery_spell_help(144, 500, "", 120).empty(),
            "Missing spell action text preserves the native spell description");
    const auto sp_145 = st.format_mastery_spell_help(145, 500,
        "Deal Fire damage and leave a Fire imprint. The slower cast hits harder than Searing Needle.", 120);
    const auto sp_165 = st.format_mastery_spell_help(165, 500,
        "Deal Lightning damage and leave a Lightning imprint. Pair with Ice for immediate Shatter.", 120);
    const auto sp_156 = st.format_mastery_spell_help(156, 500,
        "Deal Wind damage and leave a Wind imprint. Pair with Fire for a stronger Wildfire.", 120);
    ::check(sp_145.find("Power 412 + 1098 = 1510.") != std::string::npos && sp_145.size() <= 120 &&
            sp_165.find("Power 512 + 1363 = 1875.") != std::string::npos && sp_165.size() <= 120 &&
            sp_156.find("Power 687 + 1829 = 2516.") != std::string::npos && sp_156.size() <= 120,
            "Conflux Scarlet Spindle, Violet Shuttle, and Tempest Loom show power + bonus = total within 120 chars");
    ::check(st.format_mastery_spell_help(146, 500, "Fire III", 120).empty() &&
            st.format_mastery_spell_help(1, 500, "Cure", 120).empty(),
            "Non-Conflux spells are untouched on Conflux");

    // Unequipping sword (gear mismatch before next SSMA) gracefully falls back for Conflux spell help.
    emit_equip(st, 0, 0, 0, 550);
    ::check(st.format_mastery_spell_help(144, 560, "Base", 120).empty(),
            "Conflux spell help falls back cleanly while sword unequip is syncing");

    // Server confirms no sword (eligible=0, raw==total): shows Base power without bonus.
    SpellPowers cfl_nosword{};
    cfl_nosword[0] = {250, 250};
    const auto cfl_off_pkt = make_ssma_packet(1, 1, 5, "scarletweaver", make_csv({
        .level = 75, .branch = 3, .kits = kLv75Kits, .spells = cfl_nosword
    }));
    packets::on_incoming(st, 0x1FC, cfl_off_pkt.data(), cfl_off_pkt.size(), 600);
    const auto sp_off = st.format_mastery_spell_help(144, 650, "Deal Fire damage.", 120);
    ::check(sp_off.find("Base power 250.") != std::string::npos && sp_off.find('+') == std::string::npos,
            "Conflux without sword shows base power without active mastery bonus");

    cfl_nosword[0] = {0, 0};
    const auto server_off = make_ssma_packet(1, 1, 5, "scarletweaver", make_csv({
        .level = 75, .branch = 3, .kits = kLv75Kits, .spells = cfl_nosword
    }));
    packets::on_incoming(st, 0x1FC, server_off.data(), server_off.size(), 680);
    ::check(st.mastery_snapshot().valid && st.format_mastery_spell_help(144, 690, "Deal Fire damage.", 120).empty(),
            "Server zero spell pairs revert Conflux to the original description");
}

// 4b. Goetist trait #250, 56 mapped spells, excluded BLM IDs, and stale SSMA fallback.
inline void check_mastery_goetist_trait_and_spells(EngineState& st)
{
    // Goetist (astromancer, job=4, branch=1): 9 groups verified against goetist_rules.lua & blm_astromancer_specs.lua.
    st.set_active_soul(2001, 4, 1, 75, true, "test", 1000);
    ::check(st.has_active_mastery_soul(), "Goetist Lv.75 recognized as mastery Soul");
    // Representative IDs: 144, 145, 146, 147, 204, 174, 175, 176, 205 -> existing unchanged base powers at Lv.75.
    constexpr SpellPowers kGoeLv75 = {{
        {234, 234},   // 0: Stage I (144)
        {390, 390},   // 1: Stage II (145)
        {624, 624},   // 2: Stage III (146)
        {936, 936},   // 3: Stage IV (147)
        {1404, 1404}, // 4: Stage V (204)
        {480, 480},   // 5: AoE I (174)
        {960, 960},   // 6: AoE II (175)
        {1680, 1680}, // 7: AoE III (176)
        {780, 780},   // 8: Finisher / Starfall / World Ender (205, 218, 219)
    }};
    const auto goe_pkt = make_ssma_packet(1, 1, 4, "astromancer", make_csv({
        .level = 75, .branch = 1, .kits = kLv75Kits,
        .main_id = 17594, .main_dmg = 14, .eligible = 1, .spells = kGoeLv75
    }));
    packets::on_incoming(st, 0x1FC, goe_pkt.data(), goe_pkt.size(), 1100);

    // Even with unconfirmed staff swap, Goetist base power still displays (level-driven, not weapon-gated).
    const auto goe_trait = st.format_mastery_trait_help(1200, "", 120);
    ::check(goe_trait.find("Goetist base power Lv.75: Stage I-V 234-1404, AoE 480-1680, Finisher 780.") != std::string::npos &&
            goe_trait.size() <= 120,
            "Trait #250 help shows Goetist existing elemental base power summary");

    // Verify all 56 Goetist spells map to their exact group and display unchanged base power (no '+').
    int goe_mapped = 0;
    for (std::uint16_t sid = 1; sid <= 512; ++sid) {
        const int grp = mastery::spell_group_index(4, 1, sid);
        if (grp >= 0)
            ++goe_mapped;
    }
    ::check(goe_mapped == 56, "Goetist maps all 56 elemental progression, AoE, Starfall and World Ender spells");

    constexpr std::pair<std::uint16_t, unsigned> goe_checks[] = {
        {144, 234}, {169, 234}, // Stage I Fire / Water
        {145, 390}, {170, 390}, // Stage II
        {146, 624}, {171, 624}, // Stage III
        {147, 936}, {172, 936}, // Stage IV
        {204, 1404}, {214, 1404}, // Stage V
        {174, 480}, {199, 480}, // AoE I
        {175, 960}, {200, 960}, // AoE II
        {176, 1680}, {201, 1680}, // AoE III
        {205, 780}, {215, 780}, {218, 780}, {219, 780}, // Finisher / World Ender / Starfall
    };
    for (const auto& [sid, expected_pow] : goe_checks) {
        const auto h = st.format_mastery_spell_help(sid, 1200,
            sid == 218 ? "Consumes all MP for catastrophic area damage. Triggers 30s Astral Rebirth." : "Goetist - Spell",
            120);
        const std::string want = "Base power " + std::to_string(expected_pow) + ".";
        ::check(h.find(want) != std::string::npos && h.find('+') == std::string::npos && h.size() <= 120,
                "Goetist spell help shows unchanged existing base power without bonus term");
    }
    ::check(st.format_mastery_spell_help(148, 1200, "Fire V", 120).empty() &&
            st.format_mastery_spell_help(177, 1200, "Firaga IV", 120).empty() &&
            st.format_mastery_spell_help(245, 1200, "Drain", 120).empty(),
            "Excluded BLM spell IDs stay untouched on Goetist");

    // Stale Goetist SSMA falls back cleanly on both trait #250 and spell help.
    const auto stale_trait = st.format_mastery_trait_help(1100 + mastery::kFreshnessMs + 1, "Static fallback", 120);
    const auto stale_spell = st.format_mastery_spell_help(144, 1100 + mastery::kFreshnessMs + 1, "Goetist - Cinder", 120);
    ::check(stale_trait == "Static fallback" && stale_spell.empty(),
            "Stale SSMA falls back cleanly on trait #250 and native spell help");
}

// 4c. Trait #250 help for Berserker, Wayfarer, Opportunist, and Lv.20 Goetist (Stage I-IV).
inline void check_mastery_remaining_trait_helps(EngineState& st)
{
    st.set_active_soul(2001, 1, 2, 75, true, "test", 2000);
    emit_item(st, 0, 1, 16704, 1, 5, 2001);
    emit_equip(st, 0, 0, 1, 2002);
    emit_equip(st, 1, 0, 0, 2003);
    const auto brz_t_pkt = make_ssma_packet(1, 1, 1, "berserker", make_csv({
        .level = 75, .branch = 2, .kits = kLv75Kits,
        .main_id = 16704, .main_dmg = 96, .eligible = 1
    }));
    packets::on_incoming(st, 0x1FC, brz_t_pkt.data(), brz_t_pkt.size(), 2010);
    const auto brz_trait = st.format_mastery_trait_help(2020, "", 120);
    ::check(brz_trait.find("Great Axe mastery Lv.75: +166 melee, +348 WS DMG") != std::string::npos &&
            brz_trait.find("Active.") != std::string::npos && brz_trait.size() <= 120,
            "Trait #250 help shows Berserker active mastery");

    st.set_active_soul(2001, 2, 3, 75, true, "test", 2100);
    std::uint8_t clear_eq2[8]{};
    packets::on_incoming(st, 0x04F, clear_eq2, sizeof(clear_eq2), 2105);
    const auto way_t_pkt = make_ssma_packet(1, 1, 2, "blackbelt", make_csv({
        .level = 75, .branch = 3, .kits = kLv75Kits,
        .main_dmg = 33, .eligible = 1, .fist_dmg = 33
    }));
    packets::on_incoming(st, 0x1FC, way_t_pkt.data(), way_t_pkt.size(), 2110);
    const auto way_trait = st.format_mastery_trait_help(2120, "", 120);
    ::check(way_trait.find("Fist mastery Lv.75: +410 melee, +1090 WS DMG") != std::string::npos &&
            way_trait.find("Active (fist 33).") != std::string::npos && way_trait.size() <= 120,
            "Trait #250 help shows bare-fisted Wayfarer active mastery with fist DMG");

    st.set_active_soul(2001, 6, 2, 75, true, "test", 2200);
    const auto opt_t_pkt = make_ssma_packet(1, 1, 6, "bandit", make_csv({
        .level = 75, .branch = 2, .kits = kLv75Kits
    }));
    packets::on_incoming(st, 0x1FC, opt_t_pkt.data(), opt_t_pkt.size(), 2210);
    const auto opt_trait = st.format_mastery_trait_help(2220, "", 120);
    ::check(opt_trait.find("Dagger mastery Lv.75: +354 melee, +1180 WS DMG. Inactive") != std::string::npos &&
            opt_trait.size() <= 120,
            "Trait #250 help shows Opportunist inactive kit rule");

    st.set_active_soul(2001, 4, 1, 20, true, "test", 2300);
    constexpr SpellPowers kGoeLv20 = {{
        {48, 48}, {80, 80}, {128, 128}, {192, 192}, {0, 0},
        {128, 128}, {256, 256}, {448, 448}, {160, 160},
    }};
    const auto goe20_pkt = make_ssma_packet(1, 1, 4, "astromancer", make_csv({
        .level = 20, .branch = 1, .kits = kLv30Kits,
        .eligible = 1, .spells = kGoeLv20
    }));
    packets::on_incoming(st, 0x1FC, goe20_pkt.data(), goe20_pkt.size(), 2310);
    const auto goe20_trait = st.format_mastery_trait_help(2320, "", 120);
    ::check(goe20_trait.find("Goetist base power Lv.20: Stage I-IV 48-192, AoE 128-448, Finisher 160.") != std::string::npos &&
            goe20_trait.size() <= 120,
            "Trait #250 help shows Goetist Stage I-IV range below Lv.30");
}

} // namespace vanacore::soulspire::mastery_test_detail

inline void check_mastery()
{
    using namespace vanacore::soulspire;
    using namespace vanacore::soulspire::mastery_test_detail;

    check_mastery_parser();
    check_mastery_freshness_and_validation();

    EngineState preview_st;
    preview_st.set_enabled(true);
    check_mastery_preview_berserker_and_cross_soul(preview_st);
    check_mastery_preview_wayfarer_opportunist_and_level(preview_st);

    EngineState help_st;
    help_st.set_enabled(true);
    check_mastery_conflux_trait_and_spells(help_st);
    check_mastery_goetist_trait_and_spells(help_st);
    check_mastery_remaining_trait_helps(help_st);
}
