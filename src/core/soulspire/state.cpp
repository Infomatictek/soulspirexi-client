#include "state.hpp"
#include "eight_spells.hpp"
#include "spellbook_sync.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstring>

namespace vanacore::soulspire {
namespace {

struct ItemClassRange {
    std::uint16_t first, last;
    int category;
};

int equipment_class(std::uint16_t item)
{
    static constexpr ItemClassRange catalog[] = {
#include "equipment_classes.inc"
    };
    const auto it = std::lower_bound(std::begin(catalog), std::end(catalog), item,
        [](const ItemClassRange& row, std::uint16_t id) { return row.last < id; });
    return it != std::end(catalog) && it->first <= item ? it->category : -11;
}

std::string to_lower_ascii(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z')
            out.push_back(static_cast<char>(c + ('a' - 'A')));
        else if (std::isalnum(c) || c == '_' || c == '-')
            out.push_back(static_cast<char>(c));
    }
    return out;
}

std::string normalize_soul_key(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z')
            out.push_back(static_cast<char>(c + ('a' - 'A')));
        else if (std::isalnum(c))
            out.push_back(static_cast<char>(c));
    }
    return out;
}

// Minimal, zero-dependency, fail-closed JSON scanner for soul-identities.json and soul-weapon-config.json.
struct JsonScan {
    const char* p = nullptr;
    const char* end = nullptr;

    void ws() noexcept
    {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
            ++p;
    }

    bool take(char ch) noexcept
    {
        ws();
        if (p < end && *p == ch) {
            ++p;
            return true;
        }
        return false;
    }

    bool peek(char ch) noexcept
    {
        ws();
        return p < end && *p == ch;
    }

    bool parse_string(std::string& out)
    {
        ws();
        if (p >= end || *p != '"')
            return false;
        ++p;
        out.clear();
        while (p < end) {
            const char c = *p++;
            if (c == '"')
                return true;
            if (c == '\\') {
                if (p >= end)
                    return false;
                const char e = *p++;
                switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u':
                    if (end - p < 4)
                        return false;
                    p += 4;
                    out.push_back('?');
                    break;
                default:
                    return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_int(std::int64_t& out) noexcept
    {
        ws();
        if (p >= end)
            return false;
        const char* start = p;
        if (*p == '-')
            ++p;
        const char* digits = p;
        while (p < end && *p >= '0' && *p <= '9')
            ++p;
        if (p == digits) {
            p = start;
            return false;
        }
        std::int64_t v = 0;
        const auto res = std::from_chars(start, p, v);
        if (res.ec != std::errc{}) {
            p = start;
            return false;
        }
        // Skip optional fractional/exponent part if present.
        if (p < end && (*p == '.' || *p == 'e' || *p == 'E')) {
            while (p < end && (*p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-' || (*p >= '0' && *p <= '9')))
                ++p;
        }
        out = v;
        return true;
    }

    bool parse_bool(bool& out) noexcept
    {
        ws();
        if (end - p >= 4 && std::memcmp(p, "true", 4) == 0) {
            p += 4;
            out = true;
            return true;
        }
        if (end - p >= 5 && std::memcmp(p, "false", 5) == 0) {
            p += 5;
            out = false;
            return true;
        }
        return false;
    }

    bool skip_value(int depth = 0)
    {
        if (depth > 32)
            return false;
        ws();
        if (p >= end)
            return false;
        if (*p == '"') {
            std::string tmp;
            return parse_string(tmp);
        }
        if (*p == '{') {
            ++p;
            if (take('}'))
                return true;
            while (p < end) {
                std::string k;
                if (!parse_string(k) || !take(':') || !skip_value(depth + 1))
                    return false;
                if (take(','))
                    continue;
                return take('}');
            }
            return false;
        }
        if (*p == '[') {
            ++p;
            if (take(']'))
                return true;
            while (p < end) {
                if (!skip_value(depth + 1))
                    return false;
                if (take(','))
                    continue;
                return take(']');
            }
            return false;
        }
        if (*p == 't' && end - p >= 4 && std::memcmp(p, "true", 4) == 0) {
            p += 4;
            return true;
        }
        if (*p == 'f' && end - p >= 5 && std::memcmp(p, "false", 5) == 0) {
            p += 5;
            return true;
        }
        if (*p == 'n' && end - p >= 4 && std::memcmp(p, "null", 4) == 0) {
            p += 4;
            return true;
        }
        std::int64_t num = 0;
        return parse_int(num);
    }
};

} // namespace

std::string sanitize_ascii(std::string_view src, std::size_t max_len)
{
    std::string out;
    out.reserve((std::min)(src.size(), max_len));
    std::size_t i = 0;
    while (i < src.size() && out.size() < max_len) {
        const unsigned char ch = static_cast<unsigned char>(src[i]);
        if (ch == 0xE2u && i + 2 < src.size() && static_cast<unsigned char>(src[i + 1]) == 0x80u) {
            const unsigned char b2 = static_cast<unsigned char>(src[i + 2]);
            if (b2 == 0x98u || b2 == 0x99u) {
                out.push_back('\'');
                i += 3;
                continue;
            }
            if (b2 == 0x9Cu || b2 == 0x9Du) {
                out.push_back('"');
                i += 3;
                continue;
            }
            if (b2 == 0x93u || b2 == 0x94u) {
                out.push_back('-');
                i += 3;
                continue;
            }
            if (b2 == 0xA6u) {
                for (int k = 0; k < 3 && out.size() < max_len; ++k)
                    out.push_back('.');
                i += 3;
                continue;
            }
        }
        if (ch < 0x20u || ch >= 0x7Fu) {
            if (out.empty() || out.back() != ' ')
                out.push_back(' ');
            ++i;
            while (i < src.size() && (static_cast<unsigned char>(src[i]) & 0xC0u) == 0x80u)
                ++i;
            continue;
        }
        out.push_back(static_cast<char>(ch));
        ++i;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

std::string compact_action_row_name(std::string_view full, std::size_t max_chars)
{
    // Channeler Current choices share a submenu. Keep the full names for commands.
    if (full == "Attune Destruction" || full == "Attune Restoration" ||
        full == "Attune Replenishment" || full == "Attune Preservation")
        full.remove_prefix(std::string_view("Attune ").size());

    if (full.empty() || max_chars < 8)
        return std::string(full);
    if (full.size() <= max_chars)
        return std::string(full);

    // Preserve tier suffixes such as ": Ichi", ": Ni", ": San", ": II", ": III".
    const std::size_t suffix = full.rfind(": ");
    if (suffix != std::string_view::npos && (full.size() - suffix) < max_chars / 2) {
        const std::size_t tail = full.size() - suffix;
        const std::size_t reserved = tail < 6 ? 6 : tail;
        if (max_chars > reserved + 4) {
            std::size_t end = max_chars - reserved - 1;
            while (end > 0 && full[end - 1] == ' ')
                --end;
            if (end >= 3) {
                std::string out(full.substr(0, end));
                out.push_back('.');
                out.append(full.substr(suffix));
                return out;
            }
        }
    }
    std::string out(full.substr(0, max_chars - 3));
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    out.append("...");
    return out;
}

std::string format_action_description(std::string_view full, std::size_t max_chars)
{
    if (full.empty() || max_chars < 16 || full.size() <= max_chars)
        return std::string(full);
    std::size_t cut = max_chars - 3;
    std::size_t word_cut = cut;
    while (word_cut > max_chars / 2 && full[word_cut] != ' ')
        --word_cut;
    if (word_cut > max_chars / 2)
        cut = word_cut;
    while (cut > 0 && full[cut - 1] == ' ')
        --cut;
    std::string out(full.substr(0, cut));
    out.append("...");
    return out;
}

std::uint64_t EngineState::make_action_key(std::uint8_t job, std::uint8_t branch, ActionKind kind, std::uint16_t id) noexcept
{
    return (static_cast<std::uint64_t>(job) << 40) |
           (static_cast<std::uint64_t>(branch) << 32) |
           (static_cast<std::uint64_t>(static_cast<std::uint32_t>(kind)) << 16) |
           static_cast<std::uint64_t>(id);
}

void EngineState::reset_all()
{
    std::lock_guard lock(mutex_);
    identities_ = {};
    key_to_job_branch_.clear();
    registry_soul_count_ = 0;
    registry_hash_.clear();
    registry_source_ = "unloaded";
    matins_ready_ = false;
    active_ = {};
    confirmed_empty_soul_ = false;
    actions_.clear();
    action_generation_ = 0;
    visibility_.clear();
    companion_spells_.clear();
    soul_key_to_icon_asset_.clear();
    job_branch_to_icon_asset_ = {};
    active_echoes_by_id_.clear();
    companion_hash_.clear();
    companion_category_label_ = "Echoes";
    companion_system_name_ = "Soul Echoes";
    companions_enabled_.store(false, std::memory_order_release);
    has_active_echoes_.store(false, std::memory_order_release);
    dynamic_spells_.clear();
    dynamic_spellbook_hash_.clear();
    dynamic_runtime_ = {};
    dynamic_spellbook_gen_.store(0, std::memory_order_release);
    weapon_rules_.clear();
    slot_rules_.clear();
    appearance_masks_.clear();
    ranged_only_.clear();
    peers_.clear();
    bow_action_until_.clear();
    search_souls_.clear();
    weapon_config_hash_.clear();
    local_equip_main_item_id_ = 0;
    local_equip_main_skill_ = 0;
    local_equip_sub_item_id_ = 0;
    local_equip_sub_skill_ = 0;
    equipment_tracker_.clear();
    hud_ = {};
    mastery_ = {};
    mobs_.clear();
    packets_1ff_ = packets_1fc_ = packets_1fd_ = packets_1fe_ = 0;
    packets_oxhud_ = packets_oxmob_ = packets_oxtal_ = suppressed_chat_frames_ = 0;
    hooks_.clear();
    capabilities_.store(0, std::memory_order_release);
    pending_core_opens_.store(0, std::memory_order_release);
}

void EngineState::reset_session(std::uint32_t local_character_id)
{
    std::lock_guard lock(mutex_);
    matins_ready_ = false;
    active_ = {};
    confirmed_empty_soul_ = false;
    active_.character_id = local_character_id;
    peers_.clear();
    bow_action_until_.clear();
    search_souls_.clear();
    local_equip_main_item_id_ = 0;
    local_equip_main_skill_ = 0;
    local_equip_sub_item_id_ = 0;
    local_equip_sub_skill_ = 0;
    equipment_tracker_.clear();
    hud_.soul_key.clear();
    hud_.kv.clear();
    hud_.updated_ms = 0;
    mastery_ = {};
    mobs_.clear();
    companions_enabled_.store(false, std::memory_order_release);
    has_active_echoes_.store(false, std::memory_order_release);
    active_echoes_by_id_.clear();
    dynamic_runtime_ = {};
}

bool EngineState::load_identities_json(std::string_view json_text, std::string_view source_label)
{
    if (json_text.empty() || json_text.size() > 256 * 1024)
        return false;
    JsonScan s{json_text.data(), json_text.data() + json_text.size()};
    if (!s.take('{'))
        return false;

    std::array<std::array<SoulIdentityEntry, 4>, 23> next_ident{};
    std::unordered_map<std::string, std::uint16_t> next_keys;
    std::string next_hash;
    std::uint32_t count = 0;

    if (!s.peek('}')) {
        while (true) {
            std::string field;
            if (!s.parse_string(field) || !s.take(':'))
                return false;
            if (field == "registryHash") {
                if (!s.parse_string(next_hash))
                    return false;
            } else if (field == "souls") {
                if (!s.take('['))
                    return false;
                if (!s.peek(']')) {
                    while (true) {
                        if (!s.take('{'))
                            return false;
                        std::int64_t job = 0, branch = 0;
                        std::string key, name, abbr;
                        if (!s.peek('}')) {
                            while (true) {
                                std::string k;
                                if (!s.parse_string(k) || !s.take(':'))
                                    return false;
                                if (k == "jobId" || k == "job") {
                                    if (!s.parse_int(job)) return false;
                                } else if (k == "branchId" || k == "branch") {
                                    if (!s.parse_int(branch)) return false;
                                } else if (k == "key" || k == "soulKey" || k == "id") {
                                    if (!s.parse_string(key)) return false;
                                } else if (k == "name" || k == "displayName") {
                                    if (!s.parse_string(name)) return false;
                                } else if (k == "abbr" || k == "shortName" || k == "abbreviation") {
                                    if (!s.parse_string(abbr)) return false;
                                } else {
                                    if (!s.skip_value()) return false;
                                }
                                if (s.take(','))
                                    continue;
                                if (!s.take('}'))
                                    return false;
                                break;
                            }
                        } else {
                            s.take('}');
                        }
                        if (job >= 1 && job <= 22 && branch >= 1 && branch <= 3 && !name.empty() && !abbr.empty()) {
                            auto& slot = next_ident[static_cast<std::size_t>(job)][static_cast<std::size_t>(branch)];
                            if (!slot.present)
                                ++count;
                            slot.present = true;
                            slot.name = sanitize_ascii(name, 31);
                            slot.abbr = sanitize_ascii(abbr, 3);
                            slot.key = key.empty() ? normalize_soul_key(slot.name) : normalize_soul_key(key);
                            if (!slot.key.empty()) {
                                next_keys[slot.key] = static_cast<std::uint16_t>((job << 8) | branch);
                            }
                            const std::string norm_name = normalize_soul_key(slot.name);
                            if (!norm_name.empty()) {
                                next_keys[norm_name] = static_cast<std::uint16_t>((job << 8) | branch);
                            }
                        }
                        if (s.take(','))
                            continue;
                        if (!s.take(']'))
                            return false;
                        break;
                    }
                } else {
                    s.take(']');
                }
            } else {
                if (!s.skip_value())
                    return false;
            }
            if (s.take(','))
                continue;
            if (!s.take('}'))
                return false;
            break;
        }
    }
    if (count == 0)
        return false;

    std::lock_guard lock(mutex_);
    identities_ = std::move(next_ident);
    key_to_job_branch_ = std::move(next_keys);
    registry_soul_count_ = count;
    registry_hash_ = std::move(next_hash);
    registry_source_ = std::string(source_label);
    return true;
}

bool EngineState::load_weapon_config_json(std::string_view json_text)
{
    if (json_text.empty() || json_text.size() > 512 * 1024)
        return false;
    JsonScan s{json_text.data(), json_text.data() + json_text.size()};
    if (!s.take('{'))
        return false;

    std::vector<WeaponRuleRecord> next_rules;
    std::vector<SlotRule> next_slots;
    std::vector<AppearanceMaskRecord> next_masks;
    std::vector<RangedOnlyRecord> next_ranged;
    std::string next_hash;

    if (!s.peek('}')) {
        while (true) {
            std::string field;
            if (!s.parse_string(field) || !s.take(':'))
                return false;
            if (field == "weaponConfigHash" || field == "configHash" || field == "hash") {
                if (!s.parse_string(next_hash))
                    return false;
            } else if (field == "slotEligibility") {
                if (!s.take('[')) return false;
                if (!s.peek(']')) {
                    do {
                        std::array<std::int64_t, 6> row{};
                        if (!s.take('[')) return false;
                        for (std::size_t i = 0; i < row.size(); ++i) {
                            if ((i && !s.take(',')) || !s.parse_int(row[i])) return false;
                        }
                        if (!s.take(']') || row[0] < 1 || row[0] > 22 || row[1] < 1 || row[1] > 3 ||
                            row[2] < 1 || row[2] > 99 || row[3] < 0 || row[3] > 3 || row[4] < 0 ||
                            row[4] > 2 || row[5] < -10 || row[5] > 65535) return false;
                        next_slots.push_back({int(row[0]), int(row[1]), int(row[2]), int(row[3]), int(row[4]), int(row[5])});
                    } while (s.take(','));
                }
                if (!s.take(']')) return false;
            } else if (field == "rules" || field == "nativeRules" || field == "weaponRules") {
                if (!s.take('['))
                    return false;
                if (!s.peek(']')) {
                    while (true) {
                        if (!s.take('{'))
                            return false;
                        WeaponRuleRecord rec{};
                        std::int64_t job = 0, branch = 0, min_lv = 10, mode_i = 0;
                        std::int64_t main_mask = 0, sub_mask = 0, main_id = 0, sub_id = 0;
                        std::string mode_str;
                        if (!s.peek('}')) {
                            while (true) {
                                std::string k;
                                if (!s.parse_string(k) || !s.take(':'))
                                    return false;
                                if (k == "jobId" || k == "job") {
                                    if (!s.parse_int(job)) return false;
                                } else if (k == "branchId" || k == "branch") {
                                    if (!s.parse_int(branch)) return false;
                                } else if (k == "minEffectiveLevel" || k == "minLevel") {
                                    if (!s.parse_int(min_lv)) return false;
                                } else if (k == "mode") {
                                    s.ws();
                                    if (s.p < s.end && *s.p == '"') {
                                        if (!s.parse_string(mode_str)) return false;
                                    } else {
                                        if (!s.parse_int(mode_i)) return false;
                                    }
                                } else if (k == "mainSkillMask") {
                                    if (!s.parse_int(main_mask)) return false;
                                } else if (k == "subSkillMask") {
                                    if (!s.parse_int(sub_mask)) return false;
                                } else if (k == "mainItemId") {
                                    if (!s.parse_int(main_id)) return false;
                                } else if (k == "subItemId") {
                                    if (!s.parse_int(sub_id)) return false;
                                } else {
                                    if (!s.skip_value()) return false;
                                }
                                if (s.take(','))
                                    continue;
                                if (!s.take('}'))
                                    return false;
                                break;
                            }
                        } else {
                            s.take('}');
                        }

                        if (!mode_str.empty()) {
                            const std::string ml = to_lower_ascii(mode_str);
                            if (ml == "dual_2h" || ml == "dual2h") mode_i = 2;
                            else if (ml == "twohand_shield" || ml == "2h_shield") mode_i = 3;
                            else mode_i = 1;
                        }
                        if (job >= 1 && job <= 22 && branch >= 1 && branch <= 3 &&
                            min_lv >= 1 && min_lv <= 99 && mode_i >= 1 && mode_i <= 3 &&
                            main_mask != 0 && sub_mask != 0) {
                            rec.job = static_cast<std::uint8_t>(job);
                            rec.branch = static_cast<std::uint8_t>(branch);
                            rec.min_effective_level = static_cast<std::uint8_t>(min_lv);
                            rec.mode = static_cast<WeaponRuleMode>(mode_i);
                            rec.main_skill_mask = static_cast<std::uint32_t>(main_mask);
                            rec.sub_skill_mask = static_cast<std::uint32_t>(sub_mask);
                            rec.main_item_id = static_cast<std::uint16_t>(main_id);
                            rec.sub_item_id = static_cast<std::uint16_t>(sub_id);
                            next_rules.push_back(rec);
                        }
                        if (s.take(','))
                            continue;
                        if (!s.take(']'))
                            return false;
                        break;
                    }
                } else {
                    s.take(']');
                }
            } else if (field == "appearanceMasks") {
                if (!s.take('['))
                    return false;
                if (!s.peek(']')) {
                    while (true) {
                        if (!s.take('{'))
                            return false;
                        std::int64_t job = 0, branch = 0;
                        bool hide_main = false, hide_sub = false;
                        if (!s.peek('}')) {
                            while (true) {
                                std::string k;
                                if (!s.parse_string(k) || !s.take(':'))
                                    return false;
                                if (k == "jobId" || k == "job") {
                                    if (!s.parse_int(job)) return false;
                                } else if (k == "branchId" || k == "branch") {
                                    if (!s.parse_int(branch)) return false;
                                } else if (k == "hideMain") {
                                    if (!s.parse_bool(hide_main)) return false;
                                } else if (k == "hideSub") {
                                    if (!s.parse_bool(hide_sub)) return false;
                                } else {
                                    if (!s.skip_value()) return false;
                                }
                                if (s.take(','))
                                    continue;
                                if (!s.take('}'))
                                    return false;
                                break;
                            }
                        } else {
                            s.take('}');
                        }
                        if (job >= 1 && job <= 22 && branch >= 1 && branch <= 3 && (hide_main || hide_sub)) {
                            next_masks.push_back({static_cast<std::uint8_t>(job),
                                                  static_cast<std::uint8_t>(branch),
                                                  hide_main, hide_sub});
                        }
                        if (s.take(','))
                            continue;
                        if (!s.take(']'))
                            return false;
                        break;
                    }
                } else {
                    s.take(']');
                }
            } else if (field == "rangedOnly") {
                if (!s.take('['))
                    return false;
                if (!s.peek(']')) {
                    while (true) {
                        if (!s.take('{'))
                            return false;
                        std::int64_t job = 0, branch = 0;
                        bool firearm_only = false, auto_facing = false;
                        if (!s.peek('}')) {
                            while (true) {
                                std::string k;
                                if (!s.parse_string(k) || !s.take(':'))
                                    return false;
                                if (k == "jobId" || k == "job") {
                                    if (!s.parse_int(job)) return false;
                                } else if (k == "branchId" || k == "branch") {
                                    if (!s.parse_int(branch)) return false;
                                } else if (k == "firearmOnly") {
                                    if (!s.parse_bool(firearm_only)) return false;
                                } else if (k == "autoFacing") {
                                    if (!s.parse_bool(auto_facing)) return false;
                                } else {
                                    if (!s.skip_value()) return false;
                                }
                                if (s.take(','))
                                    continue;
                                if (!s.take('}'))
                                    return false;
                                break;
                            }
                        } else {
                            s.take('}');
                        }
                        if (job >= 1 && job <= 22 && branch >= 1 && branch <= 3 && (firearm_only || auto_facing)) {
                            next_ranged.push_back({static_cast<std::uint8_t>(job),
                                                   static_cast<std::uint8_t>(branch),
                                                   firearm_only, auto_facing});
                        }
                        if (s.take(','))
                            continue;
                        if (!s.take(']'))
                            return false;
                        break;
                    }
                } else {
                    s.take(']');
                }
            } else {
                if (!s.skip_value())
                    return false;
            }
            if (s.take(','))
                continue;
            if (!s.take('}'))
                return false;
            break;
        }
    }

    std::lock_guard lock(mutex_);
    weapon_rules_ = std::move(next_rules);
    slot_rules_ = std::move(next_slots);
    appearance_masks_ = std::move(next_masks);
    ranged_only_ = std::move(next_ranged);
    if (!next_hash.empty())
        weapon_config_hash_ = std::move(next_hash);
    return true;
}

bool EngineState::resolve_label(std::uint8_t job, std::uint8_t branch, bool full, std::string& out) const
{
    if (job < 1 || job > 22 || branch < 1 || branch > 3)
        return false;
    std::lock_guard lock(mutex_);
    const auto& entry = identities_[job][branch];
    if (!entry.present)
        return false;
    out = full ? entry.name : entry.abbr;
    return !out.empty();
}

bool EngineState::soul_key_to_pair(std::string_view key, std::uint8_t& job, std::uint8_t& branch) const
{
    const std::string norm = normalize_soul_key(key);
    if (norm.empty())
        return false;
    std::lock_guard lock(mutex_);
    const auto it = key_to_job_branch_.find(norm);
    if (it == key_to_job_branch_.end())
        return false;
    job = static_cast<std::uint8_t>(it->second >> 8);
    branch = static_cast<std::uint8_t>(it->second & 0xFFu);
    return true;
}

bool EngineState::pair_to_soul_key(std::uint8_t job, std::uint8_t branch, std::string& out_key) const
{
    if (job < 1 || job > 22 || branch < 1 || branch > 3)
        return false;
    std::lock_guard lock(mutex_);
    const auto& entry = identities_[job][branch];
    if (!entry.present || entry.key.empty())
        return false;
    out_key = entry.key;
    return true;
}

// SSDSB can arrive before identity, so match server keys rather than display names.
bool EngineState::matches_book_locked(std::string_view key) const
{
    if (confirmed_empty_soul_ || (active_.effective_level && active_.effective_level < 10))
        return false;
    if (key == "crimsonduelist")
        return (!active_.job || active_.job == 5) && (!active_.known || active_.branch == 1);
    if (active_.job != 0 && active_.job != 4)
        return false;
    if (key == "astromancer")
        return !active_.known || active_.branch == 1;
    if (key == "necromancer")
        return !active_.known || active_.branch == 3;
    return false;
}

void EngineState::reconcile_book_locked()
{
    if (dynamic_runtime_.active && !matches_book_locked(dynamic_runtime_.soul_key)) {
        dynamic_runtime_ = {};
        dynamic_spellbook_gen_.fetch_add(1, std::memory_order_acq_rel);
    }
}

void EngineState::set_active_soul(std::uint32_t char_id, std::uint8_t job, std::uint8_t branch,
                                  std::uint8_t effective_level, bool known, std::string_view source,
                                  std::uint64_t now_ms)
{
    std::lock_guard lock(mutex_);
    if (job != 3 || branch != 1 || !known || (effective_level && effective_level < 50) || (char_id && char_id != active_.character_id))
        matins_ready_ = false;
    if (char_id != 0)
        active_.character_id = char_id;
    if (job >= 1 && job <= 22)
        active_.job = job;
    active_.branch = (branch <= 3) ? branch : 0;
    if (effective_level > 0 && effective_level <= 99)
        active_.effective_level = effective_level;
    active_.known = known;
    // A confirmed empty slot is distinct from waiting for the first identity.
    confirmed_empty_soul_ = job != 0 && branch == 0;
    reconcile_book_locked();
    active_.source = std::string(source);
    active_.updated_ms = now_ms;
}

void EngineState::update_live_job_level(std::uint8_t job, std::uint8_t effective_level)
{
    std::lock_guard lock(mutex_);
    if ((job && job != 3) || (effective_level && effective_level < 50))
        matins_ready_ = false;
    if (job >= 1 && job <= 22) {
        if (active_.job != 0 && active_.job != job) {
            dynamic_runtime_ = {};
            confirmed_empty_soul_ = false;
            // Job changed: clear stale Soul branch until server confirms new Soul.
            active_.branch = 0;
            active_.known = false;
        }
        active_.job = job;
    }
    if (effective_level > 0 && effective_level <= 99)
        active_.effective_level = effective_level;
    reconcile_book_locked();
}

void EngineState::clear_active_soul(std::string_view reason)
{
    std::lock_guard lock(mutex_);
    mastery_ = {};
    active_.branch = 0;
    active_.known = false;
    dynamic_runtime_ = {};
    confirmed_empty_soul_ = false;
    active_.source = std::string(reason);
}

ActiveSoul EngineState::active_soul() const
{
    std::lock_guard lock(mutex_);
    return active_;
}

std::uint32_t EngineState::replace_actions(std::vector<ActionRecord> records)
{
    std::unordered_map<std::uint64_t, ActionRecord> next;
    next.reserve(records.size());
    for (auto& rec : records) {
        if (rec.job < 1 || rec.job > 22 || rec.branch < 1 || rec.branch > 3)
            continue;
        rec.name = sanitize_ascii(rec.name, 79);
        rec.description = sanitize_ascii(rec.description, 191);
        if (rec.name.empty() && rec.description.empty() && rec.icon_id == 0xFFFFu && rec.icon_id_v2 == 0xFFFFu)
            continue;
        const std::uint64_t k = make_action_key(rec.job, rec.branch, rec.kind, rec.action_id);
        next[k] = std::move(rec);
    }
    std::lock_guard lock(mutex_);
    actions_ = std::move(next);
    ++action_generation_;
    return static_cast<std::uint32_t>(actions_.size());
}

bool EngineState::upsert_action(ActionRecord rec)
{
    if (rec.job < 1 || rec.job > 22 || rec.branch < 1 || rec.branch > 3)
        return false;
    rec.name = sanitize_ascii(rec.name, 79);
    rec.description = sanitize_ascii(rec.description, 191);
    if (rec.name.empty() && rec.description.empty() && rec.icon_id == 0xFFFFu && rec.icon_id_v2 == 0xFFFFu)
        return false;
    const std::uint64_t k = make_action_key(rec.job, rec.branch, rec.kind, rec.action_id);
    std::lock_guard lock(mutex_);
    actions_[k] = std::move(rec);
    ++action_generation_;
    return true;
}

void EngineState::clear_actions()
{
    std::lock_guard lock(mutex_);
    actions_.clear();
    ++action_generation_;
}

bool EngineState::set_action_row_limit(std::uint32_t limit)
{
    if (limit < 8 || limit > 48)
        return false;
    action_row_limit_.store(limit, std::memory_order_relaxed);
    return true;
}

bool EngineState::lookup_action(ActionKind kind, std::uint16_t action_id, ActionRecord& out) const
{
    std::lock_guard lock(mutex_);
    if (kind == ActionKind::Spell && action_id >= kTrustSpellBaseId && action_id <= kTrustSpellLastSoulId) {
        if (!companions_enabled_.load(std::memory_order_acquire))
            return false;
        const auto cit = companion_spells_.find(action_id);
        if (cit == companion_spells_.end())
            return false;
        out = {};
        out.kind = ActionKind::Spell;
        out.action_id = action_id;
        out.icon_id = cit->second.icon_id;
        out.icon_id_v2 = cit->second.icon_id_v2;
        out.name = cit->second.name;
        out.description = cit->second.description;
        return true;
    }
    if (kind == ActionKind::Spell) {
        const auto dit = dynamic_spells_.find(action_id);
        if (dit != dynamic_spells_.end()) {
            if (!dynamic_runtime_.active || dynamic_runtime_.soul_key != dit->second.soul_key)
                return false;
            out = {};
            out.job = dit->second.job_id;
            out.branch = dit->second.branch_id;
            out.kind = ActionKind::Spell;
            out.action_id = action_id;
            out.name = dit->second.name;
            out.description = dit->second.description;
            return true;
        }
    }
    if (!active_.known || active_.job < 1 || active_.job > 22 || active_.branch < 1 || active_.branch > 3)
        return false;
    const auto it = actions_.find(make_action_key(active_.job, active_.branch, kind, action_id));
    if (it == actions_.end())
        return false;
    out = it->second;
    return true;
}

std::vector<ActionRecord> EngineState::search_actions(std::string_view query, std::uint32_t max_results) const
{
    std::vector<ActionRecord> out;
    if (max_results == 0)
        return out;
    std::string needle;
    needle.reserve(query.size());
    for (unsigned char c : query)
        needle.push_back(static_cast<char>(std::tolower(c)));

    std::lock_guard lock(mutex_);
    if (!active_.known || active_.job < 1 || active_.job > 22 || active_.branch < 1 || active_.branch > 3)
        return out;
    for (const auto& [key, rec] : actions_) {
        if (rec.job != active_.job || rec.branch != active_.branch)
            continue;
        if (!needle.empty()) {
            auto contains_ci = [&](std::string_view hay) {
                if (hay.size() < needle.size())
                    return false;
                for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
                    bool match = true;
                    for (std::size_t j = 0; j < needle.size(); ++j) {
                        if (std::tolower(static_cast<unsigned char>(hay[i + j])) !=
                            static_cast<unsigned char>(needle[j])) {
                            match = false;
                            break;
                        }
                    }
                    if (match)
                        return true;
                }
                return false;
            };
            if (!contains_ci(rec.name) && !contains_ci(rec.description))
                continue;
        }
        out.push_back(rec);
        if (out.size() >= max_results)
            break;
    }
    return out;
}

std::uint32_t EngineState::replace_visibility(const std::vector<VisibilityRecord>& records)
{
    std::unordered_map<std::uint64_t, VisibilityRecord> next;
    next.reserve(records.size());
    for (auto rec : records) {
        if (rec.job < 1 || rec.job > 22 || rec.branch < 1 || rec.branch > 3)
            continue;
        if (rec.action == VisibilityRuleAction::Show)
            rec.min_effective_level = static_cast<std::uint8_t>(kit_unlock(rec.min_effective_level));
        next[make_action_key(rec.job, rec.branch, rec.kind, rec.action_id)] = rec;
    }
    std::lock_guard lock(mutex_);
    visibility_ = std::move(next);
    dynamic_spellbook_gen_.fetch_add(1, std::memory_order_acq_rel);
    return static_cast<std::uint32_t>(visibility_.size());
}

void EngineState::clear_visibility()
{
    std::lock_guard lock(mutex_);
    dynamic_spellbook_gen_.fetch_add(1, std::memory_order_acq_rel);
    visibility_.clear();
}

VisibilityDecision EngineState::decide_visibility(ActionKind kind, std::uint16_t action_id, std::uint8_t level_override) const
{
    std::lock_guard lock(mutex_);
    if (kind == ActionKind::Spell && action_id >= kTrustSpellBaseId && action_id <= kTrustSpellMaxId) {
        // Only server-authorized Soul Companions are visible in the Trust range.
        if (action_id > kTrustSpellLastSoulId)
            return VisibilityDecision::Hide;
        if (!companions_enabled_.load(std::memory_order_acquire))
            return VisibilityDecision::Hide;
        return companion_spells_.count(action_id) > 0 ? VisibilityDecision::Show : VisibilityDecision::Hide;
    }
    if (kind == ActionKind::Spell) {
        const auto slot = dynamic_spells_.find(action_id);
        const bool is_dynamic_slot = slot != dynamic_spells_.end();
        if (is_dynamic_slot && (slot->second.soul_key != dynamic_runtime_.soul_key ||
            (active_.effective_level && active_.effective_level < slot->second.unlock_level)))
            return VisibilityDecision::Hide;
        if (dynamic_runtime_.active) {
            if (dynamic_runtime_.soul_key == "crimsonduelist" && !is_dynamic_slot && dynamic_runtime_.replace_base)
                return VisibilityDecision::Hide;
            for (const std::uint16_t allowed_id : dynamic_runtime_.allowed_spells) {
                if (allowed_id == action_id)
                    return VisibilityDecision::Show;
            }
            if (is_dynamic_slot || dynamic_runtime_.replace_base)
                return VisibilityDecision::Hide;
        } else if (is_dynamic_slot) {
            return VisibilityDecision::Hide;
        }
    }
    if (kind == ActionKind::Ability && dynamic_runtime_.active && dynamic_runtime_.replace_base_abilities) {
        const std::uint16_t server_id = action_id >= 512u ? static_cast<std::uint16_t>(action_id - 512u) : action_id;
        for (const std::uint16_t allowed_id : dynamic_runtime_.allowed_abilities) {
            if (allowed_id == action_id || allowed_id == server_id)
                return VisibilityDecision::Show;
        }
        return VisibilityDecision::Hide;
    }
    if (!active_.known || active_.job < 1 || active_.job > 22 || active_.branch < 1 || active_.branch > 3)
        return VisibilityDecision::Unmanaged;
    const std::uint8_t level = level_override > 0 ? level_override : active_.effective_level;
    if (level == 0)
        return VisibilityDecision::Unmanaged;
    const auto it = visibility_.find(make_action_key(active_.job, active_.branch, kind, action_id));
    if (it == visibility_.end())
        return VisibilityDecision::Unmanaged;
    const auto& rule = it->second;
    if (rule.action == VisibilityRuleAction::Hide) {
        return level >= rule.min_effective_level ? VisibilityDecision::Hide : VisibilityDecision::Unmanaged;
    }
    return level >= rule.min_effective_level ? VisibilityDecision::Show : VisibilityDecision::Hide;
}

bool EngineState::load_companions_json(std::string_view json_text)
{
    if (json_text.empty() || json_text.size() > 256 * 1024)
        return false;
    JsonScan s{json_text.data(), json_text.data() + json_text.size()};
    if (!s.take('{'))
        return false;

    std::unordered_map<std::uint16_t, CompanionSpellEntry> next_spells;
    std::string next_hash;
    std::string next_category = "Echoes";
    std::string next_system_name = "Soul Echoes";

    while (!s.take('}')) {
        std::string key;
        if (!s.parse_string(key) || !s.take(':'))
            return false;
        if (key == "companionHash") {
            if (!s.parse_string(next_hash))
                return false;
        } else if (key == "categoryLabel") {
            if (!s.parse_string(next_category))
                return false;
        } else if (key == "systemName") {
            if (!s.parse_string(next_system_name))
                return false;
        } else if (key == "companions") {
            if (!s.take('['))
                return false;
            while (!s.take(']')) {
                if (!s.take('{'))
                    return false;
                CompanionSpellEntry rec{};
                while (!s.take('}')) {
                    std::string fkey;
                    if (!s.parse_string(fkey) || !s.take(':'))
                        return false;
                    if (fkey == "spellId") {
                        std::int64_t v = 0;
                        if (!s.parse_int(v)) return false;
                        if (v >= kTrustSpellBaseId && v <= kTrustSpellLastSoulId)
                            rec.spell_id = static_cast<std::uint16_t>(v);
                    } else if (fkey == "iconId") {
                        std::int64_t v = 0;
                        if (!s.parse_int(v)) return false;
                        if (v >= 0 && v <= 0xFFFE)
                            rec.icon_id = static_cast<std::uint16_t>(v);
                    } else if (fkey == "iconIdV2") {
                        std::int64_t v = 0;
                        if (!s.parse_int(v)) return false;
                        if (v >= 0 && v <= 0xFFFE)
                            rec.icon_id_v2 = static_cast<std::uint16_t>(v);
                    } else if (fkey == "jobId") {
                        std::int64_t v = 0;
                        if (!s.parse_int(v)) return false;
                        if (v >= 1 && v <= 22)
                            rec.job_id = static_cast<std::uint8_t>(v);
                    } else if (fkey == "branchId" || fkey == "branch") {
                        std::int64_t v = 0;
                        if (!s.parse_int(v)) return false;
                        if (v >= 1 && v <= 3)
                            rec.branch_id = static_cast<std::uint8_t>(v);
                    } else if (fkey == "soulId") {
                        if (!s.parse_string(rec.soul_id)) return false;
                    } else if (fkey == "canonicalKey") {
                        if (!s.parse_string(rec.canonical_key)) return false;
                    } else if (fkey == "internalKey") {
                        if (!s.parse_string(rec.internal_key)) return false;
                    } else if (fkey == "abbreviation") {
                        if (!s.parse_string(rec.abbreviation)) return false;
                    } else if (fkey == "iconAsset") {
                        if (!s.parse_string(rec.icon_asset)) return false;
                    } else if (fkey == "displayName") {
                        if (!s.parse_string(rec.name)) return false;
                    } else if (fkey == "description") {
                        if (!s.parse_string(rec.description)) return false;
                    } else {
                        if (!s.skip_value()) return false;
                    }
                    s.take(',');
                }
                if (rec.spell_id >= kTrustSpellBaseId && rec.spell_id <= kTrustSpellLastSoulId && !rec.name.empty()) {
                    rec.name = sanitize_ascii(rec.name, 79);
                    rec.description = sanitize_ascii(rec.description, 191);
                    if (!rec.name.empty()) {
                        next_spells[rec.spell_id] = std::move(rec);
                    }
                }
                s.take(',');
            }
        } else {
            if (!s.skip_value())
                return false;
        }
        s.take(',');
    }

    if (next_spells.empty())
        return false;

    std::unordered_map<std::string, std::string> next_icon_map;
    std::array<std::array<std::string, 4>, 23> next_job_branch_icons{};
    for (const auto& [sid, entry] : next_spells) {
        (void)sid;
        if (entry.icon_asset.empty())
            continue;
        if (entry.job_id >= 1 && entry.job_id <= 22 && entry.branch_id >= 1 && entry.branch_id <= 3) {
            next_job_branch_icons[entry.job_id][entry.branch_id] = entry.icon_asset;
        }
        if (!entry.canonical_key.empty()) {
            next_icon_map[normalize_soul_key(entry.canonical_key)] = entry.icon_asset;
        }
        if (!entry.internal_key.empty()) {
            next_icon_map[normalize_soul_key(entry.internal_key)] = entry.icon_asset;
        }
        if (!entry.soul_id.empty()) {
            next_icon_map[to_lower_ascii(entry.soul_id)] = entry.icon_asset;
        }
        if (!entry.name.empty()) {
            next_icon_map[normalize_soul_key(entry.name)] = entry.icon_asset;
        }
    }

    std::lock_guard lock(mutex_);
    companion_spells_ = std::move(next_spells);
    soul_key_to_icon_asset_ = std::move(next_icon_map);
    job_branch_to_icon_asset_ = std::move(next_job_branch_icons);
    companion_hash_ = std::move(next_hash);
    companion_category_label_ = next_category.empty() ? std::string("Echoes") : std::move(next_category);
    companion_system_name_ = next_system_name.empty() ? std::string("Soul Echoes") : std::move(next_system_name);
    return true;
}

std::string EngineState::companion_category_label() const
{
    std::lock_guard lock(mutex_);
    return companion_category_label_.empty() ? std::string("Echoes") : companion_category_label_;
}

std::string EngineState::companion_system_name() const
{
    std::lock_guard lock(mutex_);
    return companion_system_name_.empty() ? std::string("Soul Echoes") : companion_system_name_;
}

bool EngineState::observe_sscmp_frame(std::string_view payload)
{
    if (payload.empty())
        return false;

    // Active Echo identity sync frames:
    //   E|CLEAR
    //   E|DEL|<entityId>
    //   E|SET|<entityId>|<canonicalKey>|<abbr>|<name>
    if (payload.starts_with("E|")) {
        const std::string_view rest = payload.substr(2);
        if (rest == "CLEAR") {
            std::lock_guard lock(mutex_);
            active_echoes_by_id_.clear();
            has_active_echoes_.store(false, std::memory_order_release);
            return true;
        }
        if (rest.starts_with("DEL|")) {
            std::uint32_t eid = 0;
            const std::string_view id_sv = rest.substr(4);
            const auto res = std::from_chars(id_sv.data(), id_sv.data() + id_sv.size(), eid);
            if (res.ec != std::errc{} || eid == 0)
                return false;
            std::lock_guard lock(mutex_);
            active_echoes_by_id_.erase(eid);
            has_active_echoes_.store(!active_echoes_by_id_.empty(), std::memory_order_release);
            return true;
        }
        if (rest.starts_with("SET|")) {
            // SET|<eid>|<soulKey>|<abbr>|<name>
            const std::string_view body = rest.substr(4);
            const std::size_t b1 = body.find('|');
            if (b1 == std::string_view::npos) return false;
            const std::size_t b2 = body.find('|', b1 + 1);
            if (b2 == std::string_view::npos) return false;
            const std::size_t b3 = body.find('|', b2 + 1);
            if (b3 == std::string_view::npos) return false;
            std::uint32_t eid = 0;
            const std::string_view id_sv = body.substr(0, b1);
            const auto res = std::from_chars(id_sv.data(), id_sv.data() + id_sv.size(), eid);
            if (res.ec != std::errc{} || eid == 0)
                return false;
            const std::string soul_key = normalize_soul_key(body.substr(b1 + 1, b2 - b1 - 1));
            const std::string abbr = sanitize_ascii(body.substr(b2 + 1, b3 - b2 - 1), 8);
            const std::string name = sanitize_ascii(body.substr(b3 + 1), 32);
            if (soul_key.empty() || name.empty())
                return false;
            std::lock_guard lock(mutex_);
            std::string asset;
            if (const auto ait = soul_key_to_icon_asset_.find(soul_key); ait != soul_key_to_icon_asset_.end()) {
                asset = ait->second;
            } else {
                asset = kNeutralEchoIconAsset;
            }
            ActiveEchoIdentity rec{};
            rec.entity_id = eid;
            rec.soul_key = soul_key;
            rec.abbr = abbr;
            rec.name = name;
            rec.icon_asset = std::move(asset);
            active_echoes_by_id_[eid] = std::move(rec);
            has_active_echoes_.store(true, std::memory_order_release);
            return true;
        }
        return false;
    }

    bool parsed = false;
    std::size_t pos = 0;
    while (pos < payload.size()) {
        const std::size_t bar = payload.find('|', pos);
        const std::string_view part = (bar == std::string_view::npos)
            ? payload.substr(pos)
            : payload.substr(pos, bar - pos);
        if (part.starts_with("enabled=")) {
            const std::string_view val = part.substr(8);
            const bool on = (val == "1" || val == "true");
            companions_enabled_.store(on, std::memory_order_release);
            if (!on) {
                std::lock_guard lock(mutex_);
                active_echoes_by_id_.clear();
                has_active_echoes_.store(false, std::memory_order_release);
            }
            parsed = true;
        }
        if (bar == std::string_view::npos)
            break;
        pos = bar + 1;
    }
    return parsed;
}

std::uint32_t EngineState::active_echo_count() const
{
    std::lock_guard lock(mutex_);
    return static_cast<std::uint32_t>(active_echoes_by_id_.size());
}

bool EngineState::lookup_active_echo_by_id(std::uint32_t entity_id, ActiveEchoIdentity& out) const
{
    if (entity_id == 0)
        return false;
    std::lock_guard lock(mutex_);
    const auto it = active_echoes_by_id_.find(entity_id);
    if (it == active_echoes_by_id_.end())
        return false;
    out = it->second;
    return true;
}

void EngineState::reconcile_party_roster(const std::uint32_t* member_ids, std::size_t count)
{
    std::lock_guard lock(mutex_);
    if (active_echoes_by_id_.empty())
        return;
    for (auto it = active_echoes_by_id_.begin(); it != active_echoes_by_id_.end(); ) {
        bool present = false;
        if (member_ids != nullptr) {
            for (std::size_t i = 0; i < count; ++i) {
                if (member_ids[i] == it->first) {
                    present = true;
                    break;
                }
            }
        }
        if (!present)
            it = active_echoes_by_id_.erase(it);
        else
            ++it;
    }
    has_active_echoes_.store(!active_echoes_by_id_.empty(), std::memory_order_release);
}

bool EngineState::resolve_soul_icon_asset(std::string_view soul_key, std::string& out_asset) const
{
    const std::string norm = normalize_soul_key(soul_key);
    if (norm.empty())
        return false;
    std::lock_guard lock(mutex_);
    if (const auto it = soul_key_to_icon_asset_.find(norm); it != soul_key_to_icon_asset_.end()) {
        out_asset = it->second;
        return true;
    }
    if (const auto jb_it = key_to_job_branch_.find(norm); jb_it != key_to_job_branch_.end()) {
        const std::uint8_t job = static_cast<std::uint8_t>((jb_it->second >> 8) & 0xFFu);
        const std::uint8_t branch = static_cast<std::uint8_t>(jb_it->second & 0xFFu);
        if (job >= 1 && job <= 22 && branch >= 1 && branch <= 3 && !job_branch_to_icon_asset_[job][branch].empty()) {
            out_asset = job_branch_to_icon_asset_[job][branch];
            return true;
        }
    }
    return false;
}

bool EngineState::resolve_party_member_icon_asset(std::uint32_t entity_id, std::string& out_asset) const
{
    if (entity_id == 0)
        return false;

    std::lock_guard lock(mutex_);

    // 1. Active Soul Echoes: authoritative Soul icon when known, neutral Echo fallback otherwise.
    if (const auto echo_it = active_echoes_by_id_.find(entity_id); echo_it != active_echoes_by_id_.end()) {
        out_asset = echo_it->second.icon_asset.empty() ? std::string(kNeutralEchoIconAsset) : echo_it->second.icon_asset;
        return true;
    }
    if (is_echo_entity_id(entity_id)) {
        out_asset = kNeutralEchoIconAsset;
        return true;
    }

    auto resolve_job_branch_locked = [&](std::uint8_t job, std::uint8_t branch, std::uint8_t effective_level) -> bool {
        if (job < 1 || job > 22 || branch < 1 || branch > 3)
            return false;
        // Characters below level 10 have not unlocked Souls; never show a fallback Soul icon.
        if (effective_level > 0 && effective_level < 10)
            return false;
        if (!job_branch_to_icon_asset_[job][branch].empty()) {
            out_asset = job_branch_to_icon_asset_[job][branch];
            return true;
        }
        const SoulIdentityEntry& entry = identities_[job][branch];
        if (!entry.present)
            return false;
        for (const std::string_view candidate : {std::string_view(entry.key), std::string_view(entry.name)}) {
            const std::string norm = normalize_soul_key(candidate);
            if (norm.empty())
                continue;
            if (const auto icon_it = soul_key_to_icon_asset_.find(norm); icon_it != soul_key_to_icon_asset_.end()) {
                out_asset = icon_it->second;
                return true;
            }
        }
        return false;
    };

    // 2. Local player character (authoritative ActiveSoul from 0x1FF / 0x1FC).
    if (active_.known && active_.character_id == entity_id)
        return resolve_job_branch_locked(active_.job, active_.branch, active_.effective_level);

    // 3. Peer party players (authoritative PeerSoulRecord from 0x1FF / peer broadcast).
    if (const auto peer_it = peers_.find(entity_id); peer_it != peers_.end()) {
        return resolve_job_branch_locked(peer_it->second.job, peer_it->second.branch, peer_it->second.effective_level);
    }

    return false;
}

void EngineState::set_companions_enabled(bool on) noexcept
{
    companions_enabled_.store(on, std::memory_order_release);
}

std::uint32_t EngineState::companion_spell_count() const
{
    std::lock_guard lock(mutex_);
    return static_cast<std::uint32_t>(companion_spells_.size());
}

bool EngineState::load_dynamic_spellbooks_json(std::string_view json_text)
{
    if (json_text.empty() || json_text.size() > 512 * 1024)
        return false;
    JsonScan s{json_text.data(), json_text.data() + json_text.size()};
    if (!s.take('{'))
        return false;

    std::unordered_map<std::uint16_t, DynamicSpellEntry> next_spells;
    std::string next_hash;

    while (!s.take('}')) {
        std::string key;
        if (!s.parse_string(key) || !s.take(':'))
            return false;
        if (key == "spellbookHash") {
            if (!s.parse_string(next_hash))
                return false;
        } else if (key == "spellbooks") {
            if (!s.take('['))
                return false;
            while (!s.take(']')) {
                if (!s.take('{'))
                    return false;
                std::string soul_key;
                std::int64_t job_id = 0, branch_id = 0;
                std::vector<DynamicSpellEntry> book_spells;
                while (!s.take('}')) {
                    std::string bkey;
                    if (!s.parse_string(bkey) || !s.take(':'))
                        return false;
                    if (bkey == "canonicalKey") {
                        if (!s.parse_string(soul_key)) return false;
                    } else if (bkey == "jobId") {
                        if (!s.parse_int(job_id)) return false;
                    } else if (bkey == "branchId") {
                        if (!s.parse_int(branch_id)) return false;
                    } else if (bkey == "spells") {
                        if (!s.take('[')) return false;
                        while (!s.take(']')) {
                            if (!s.take('{')) return false;
                            DynamicSpellEntry rec{};
                            while (!s.take('}')) {
                                std::string fkey;
                                if (!s.parse_string(fkey) || !s.take(':')) return false;
                                if (fkey == "spellId") {
                                    std::int64_t v = 0;
                                    if (!s.parse_int(v)) return false;
                                    if (v >= 1 && v <= 1023) rec.spell_id = static_cast<std::uint16_t>(v);
                                } else if (fkey == "name") {
                                    if (!s.parse_string(rec.name)) return false;
                                } else if (fkey == "description") {
                                    if (!s.parse_string(rec.description)) return false;
                                } else if (fkey == "clientMagicType") {
                                    std::int64_t v = 2;
                                    if (!s.parse_int(v)) return false;
                                    rec.client_magic_type = static_cast<std::uint16_t>(v);
                                } else if (fkey == "clientElement") {
                                    std::int64_t v = 7;
                                    if (!s.parse_int(v)) return false;
                                    rec.client_element = static_cast<std::uint16_t>(v);
                                } else if (fkey == "clientValidTargets") {
                                    std::int64_t v = 1;
                                    if (!s.parse_int(v)) return false;
                                    rec.client_valid_targets = static_cast<std::uint16_t>(v);
                                } else if (fkey == "serverSkill") {
                                    std::int64_t v = 37;
                                    if (!s.parse_int(v)) return false;
                                    rec.server_skill = static_cast<std::uint16_t>(v);
                                } else if (fkey == "iconSource") {
                                    std::int64_t v = 0;
                                    if (!s.parse_int(v)) return false;
                                    if (v > 0 && v < 512) rec.icon_source = static_cast<std::uint16_t>(v);
                                } else if (fkey == "mpCost") {
                                    std::int64_t v = 0;
                                    if (!s.parse_int(v)) return false;
                                    rec.mp_cost = static_cast<std::uint16_t>(v);
                                } else if (fkey == "clientCastQuarterSec") {
                                    std::int64_t v = 4;
                                    if (!s.parse_int(v)) return false;
                                    rec.client_cast_qsec = static_cast<std::uint8_t>(v);
                                } else if (fkey == "clientRecastQuarterSec") {
                                    std::int64_t v = 32;
                                    if (!s.parse_int(v)) return false;
                                    rec.client_recast_qsec = static_cast<std::uint8_t>(v);
                                } else if (fkey == "unlockLevel") {
                                    std::int64_t v = 1;
                                    if (!s.parse_int(v)) return false;
                                    rec.unlock_level = static_cast<std::uint8_t>(kit_unlock(static_cast<unsigned>(v)));
                                } else {
                                    if (!s.skip_value()) return false;
                                }
                                s.take(',');
                            }
                            if (rec.spell_id >= 1 && rec.spell_id <= 1023 && !rec.name.empty()) {
                                rec.name = sanitize_ascii(rec.name, 79);
                                rec.description = sanitize_ascii(rec.description, 191);
                                if (!rec.name.empty())
                                    book_spells.push_back(std::move(rec));
                            }
                            s.take(',');
                        }
                    } else {
                        if (!s.skip_value()) return false;
                    }
                    s.take(',');
                }
                const std::string norm_soul = normalize_soul_key(soul_key);
                for (auto& rec : book_spells) {
                    rec.soul_key = norm_soul;
                    rec.job_id = static_cast<std::uint8_t>(job_id);
                    rec.branch_id = static_cast<std::uint8_t>(branch_id);
                    next_spells[rec.spell_id] = std::move(rec);
                }
                s.take(',');
            }
        } else {
            if (!s.skip_value())
                return false;
        }
        s.take(',');
    }

    if (next_spells.empty())
        return false;

    std::lock_guard lock(mutex_);
    dynamic_spells_ = std::move(next_spells);
    dynamic_spellbook_hash_ = std::move(next_hash);
    dynamic_spellbook_gen_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool EngineState::observe_ssdsb_frame(std::string_view payload)
{
    if (payload.empty())
        return false;

    DynamicSpellbookRuntime next{};
    bool compact = false;
    bool parsed = false;
    std::size_t pos = 0;
    while (pos < payload.size()) {
        const std::size_t bar = payload.find('|', pos);
        const std::string_view part = (bar == std::string_view::npos)
            ? payload.substr(pos)
            : payload.substr(pos, bar - pos);
        const std::size_t eq = part.find('=');
        if (eq != std::string_view::npos && eq > 0) {
            const std::string_view k = part.substr(0, eq);
            const std::string_view v = part.substr(eq + 1);
            if (k == "active") {
                next.active = (v == "1" || v == "true");
                parsed = true;
            } else if (k == "replace_base") {
                next.replace_base = (v == "1" || v == "true");
            } else if (k == "replace_base_abilities") {
                next.replace_base_abilities = (v == "1" || v == "true");
            } else if (k == "soul") {
                next.soul_key = normalize_soul_key(v);
            } else if (k == "level") {
                std::uint32_t lv = 0;
                if (std::from_chars(v.data(), v.data() + v.size(), lv).ec == std::errc{})
                    next.level = static_cast<std::uint8_t>(lv);
            } else if (k == "pet_type") {
                next.pet_type = to_lower_ascii(v);
            } else if (k == "pet_alive") {
                next.pet_alive = (v == "1" || v == "true");
            } else if (k == "pet_defeated") {
                next.pet_defeated = (v == "1" || v == "true");
            } else if (k == "pet_owned") {
                next.pet_owned = (v == "1" || v == "true");
            } else if (k == "weapon_skill") {
                std::uint32_t ws = 0;
                if (std::from_chars(v.data(), v.data() + v.size(), ws).ec == std::errc{})
                    next.weapon_skill = static_cast<std::uint16_t>(ws);
            } else if (k == "stance") {
                next.stance = to_lower_ascii(v);
            } else if (k == "ranges") {
                // The server compresses only the long Thornveil book. Keep
                // old comma-separated frames and other Souls independent.
                if (compact || next.soul_key != "crimsonduelist" || !next.allowed_spells.empty())
                    return false;
                compact = true;
                if (!spellbook_sync::parse_thorn_ranges(v, next.allowed_spells))
                    return false;
            } else if (k == "allowed") {
                if (compact)
                    return false;
                spellbook_sync::parse_action_ids(v, next.allowed_spells, 1, 1023);
            } else if (k == "allowed_abilities") {
                spellbook_sync::parse_action_ids(v, next.allowed_abilities, 0, 2047);
            }
        }
        if (bar == std::string_view::npos)
            break;
        pos = bar + 1;
    }

    if (!parsed)
        return false;

    std::lock_guard lock(mutex_);
    if (compact && (!next.active || !next.replace_base || next.soul_key != "crimsonduelist"))
        return false;
    if (next.active && ((next.level && next.level < 10) || !matches_book_locked(next.soul_key)))
        return false;
    if (dynamic_runtime_.soul_key != next.soul_key)
        dynamic_spellbook_gen_.fetch_add(1, std::memory_order_acq_rel);
    dynamic_runtime_ = std::move(next);
    return true;
}

bool EngineState::dynamic_spellbook_active() const
{
    std::lock_guard lock(mutex_);
    return dynamic_runtime_.active;
}

bool EngineState::is_dynamic_non_blu_spell_allowed(std::uint16_t spell_id) const
{
    std::lock_guard lock(mutex_);
    if (!dynamic_runtime_.active)
        return false;
    const auto dit = dynamic_spells_.find(spell_id);
    if (dit == dynamic_spells_.end())
        return false;
    // Only authorized non-Blue spells may bypass the menu's Blue Magic check for IDs >= 512.
    if (dit->second.soul_key != dynamic_runtime_.soul_key ||
        (active_.effective_level && active_.effective_level < dit->second.unlock_level) ||
        dit->second.client_magic_type == 6u)
        return false;
    for (const std::uint16_t allowed_id : dynamic_runtime_.allowed_spells) {
        if (allowed_id == spell_id)
            return true;
    }
    return false;
}

int EngineState::resolve_classic_spell_name(std::string_view name) const
{
    std::lock_guard lock(mutex_);
    if (!enabled() || !active_.known || active_.effective_level < 10 ||
        (active_.job != 5 && active_.job != 7) || (dynamic_runtime_.active && dynamic_runtime_.replace_base))
        return 0;
    const auto query = to_lower_ascii(name);
    for (const auto& spell : eight_spells::catalog) {
        if (active_.job != spell.job || active_.branch != spell.branch ||
            active_.effective_level < spell.level || query != to_lower_ascii(spell.title))
            continue;
        const auto key = make_action_key(spell.job, spell.branch, ActionKind::Spell, spell.id);
        const auto action = actions_.find(key);
        const auto rule = visibility_.find(key);
        if (action == actions_.end() || action->second.name != spell.title || rule == visibility_.end() ||
            rule->second.action != VisibilityRuleAction::Show || rule->second.min_effective_level != spell.level ||
            dynamic_spells_.count(spell.id))
            return 0;
        return spell.id;
    }
    return 0;
}

int EngineState::resolve_dynamic_spell_name(std::string_view name, int magic_type) const
{
    std::lock_guard lock(mutex_);
    if (!dynamic_runtime_.active)
        return 0;

    const std::string query = to_lower_ascii(name);
    for (const auto& [spell_id, spell] : dynamic_spells_) {
        if (spell.soul_key != dynamic_runtime_.soul_key || spell.client_magic_type == 6u ||
            (magic_type != 0 && magic_type != spell.client_magic_type) ||
            to_lower_ascii(spell.name) != query)
            continue;

        if (active_.effective_level && active_.effective_level < spell.unlock_level)
            return -2;
        const auto& allowed = dynamic_runtime_.allowed_spells;
        return std::find(allowed.begin(), allowed.end(), spell_id) != allowed.end() ? spell_id : -2;
    }
    return 0;
}

std::vector<DynamicSpellEntry> EngineState::all_dynamic_spells() const
{
    std::lock_guard lock(mutex_);
    std::vector<DynamicSpellEntry> out;
    if (!enabled() || !active_.known || active_.effective_level < 10 || !dynamic_runtime_.active)
        return out;
    out.reserve(dynamic_spells_.size());
    for (const auto& [sid, rec] : dynamic_spells_) {
        if (rec.job_id == active_.job && rec.branch_id == active_.branch &&
            rec.soul_key == dynamic_runtime_.soul_key)
            out.push_back(rec);
    }
    return out;
}

bool EngineState::allows_equipment_slot(std::uint32_t slot, std::uint16_t item) const
{
    if (!item || slot > 3) return true;
    std::lock_guard lock(mutex_);
    return allows_equipment_slot_locked(slot, item);
}

// An item-level display has no selected slot. Keep the native job eligibility
// if at least one of the item's slots is still available to this Soul.
std::uint32_t EngineState::restricted_equipment_job(std::uint16_t slots, std::uint16_t item) const
{
    if (!enabled() || !item || !slots || (slots & ~0xFu)) return 0;
    std::lock_guard lock(mutex_);
    if (!active_.known || active_.job < 1 || active_.job > 22) return 0;
    for (unsigned slot = 0; slot < 4; ++slot) {
        if ((slots & (1u << slot)) && allows_equipment_slot_locked(slot, item)) return 0;
        if (ranged_slots::remapped_source_slot(active_.job, active_.branch, active_.effective_level, item, slot) >= 0 &&
            allows_equipment_slot_locked(slot, item))
            return 0;
    }
    return 1u << active_.job;
}

bool EngineState::allows_equipment_slot_locked(std::uint32_t slot, std::uint16_t item) const
{
    if (!active_.known) return true;
    const auto ranged = ranged_slots::slot_decision(active_.job, active_.branch, active_.effective_level, slot, item);
    if (ranged != ranged_slots::SlotDecision::Unmanaged)
        return ranged == ranged_slots::SlotDecision::Allow;
    bool restricted = false;
    const int category = equipment_class(item);
    if (slot == 3 && item && ranged_slots::is_bladewheel(active_.job, active_.branch, active_.effective_level))
        return category == 0 || category == -10; // Native slot check still applies to stat items.
    for (const auto& rule : slot_rules_) {
        if (rule.job != active_.job || rule.branch != active_.branch ||
            rule.slot != static_cast<int>(slot) || active_.effective_level < rule.level) continue;
        restricted = true;
        if (rule.selector == 2 && rule.value == item) return true;
        if (rule.selector == 1 && (rule.value == category ||
            (rule.value == -9 && category <= -1 && category >= -8))) return true;
    }
    return !restricted;
}

bool EngineState::has_weapon_rules_for_active() const
{
    std::lock_guard lock(mutex_);
    if (!active_.known || active_.job < 1 || active_.branch < 1 || active_.effective_level == 0)
        return false;
    for (const auto& r : weapon_rules_) {
        if (r.job == active_.job && r.branch == active_.branch && active_.effective_level >= r.min_effective_level)
            return true;
    }
    return false;
}

bool EngineState::allows_sub_weapon(std::uint16_t main_skill, std::uint16_t main_item_id,
                                    std::uint16_t sub_skill, std::uint16_t sub_item_id) const
{
    if (main_skill == 0 || main_skill >= 32 || sub_skill == 0 || sub_skill >= 32)
        return false;
    std::lock_guard lock(mutex_);
    if (!active_.known || active_.job < 1 || active_.branch < 1 || active_.effective_level == 0)
        return false;
    const std::uint32_t mbit = 1u << main_skill;
    const std::uint32_t sbit = 1u << sub_skill;
    for (const auto& r : weapon_rules_) {
        if (r.job != active_.job || r.branch != active_.branch) continue;
        if (active_.effective_level < r.min_effective_level) continue;
        if (r.mode != WeaponRuleMode::Dual1H && r.mode != WeaponRuleMode::Dual2H) continue;
        if ((r.main_skill_mask & mbit) == 0 || (r.sub_skill_mask & sbit) == 0) continue;
        if (r.main_item_id != 0 && r.main_item_id != main_item_id) continue;
        if (r.sub_item_id != 0 && r.sub_item_id != sub_item_id) continue;
        return true;
    }
    return false;
}

bool EngineState::allows_dual_2h_menu_item(std::uint16_t sub_skill, std::uint16_t sub_item_id) const
{
    if (sub_skill == 0 || sub_skill >= 32)
        return false;
    std::lock_guard lock(mutex_);
    if (!active_.known || active_.job < 1 || active_.branch < 1 || active_.effective_level == 0)
        return false;
    const std::uint32_t sbit = 1u << sub_skill;
    for (const auto& r : weapon_rules_) {
        if (r.job != active_.job || r.branch != active_.branch) continue;
        if (active_.effective_level < r.min_effective_level) continue;
        if (r.mode != WeaponRuleMode::Dual2H) continue;
        if ((r.sub_skill_mask & sbit) == 0) continue;
        if (r.sub_item_id != 0 && r.sub_item_id != sub_item_id) continue;
        return true;
    }
    return false;
}

bool EngineState::allows_2h_main_with_sub(std::uint16_t main_skill, std::uint16_t main_item_id,
                                          std::uint16_t sub_skill, std::uint16_t sub_item_id) const
{
    if (main_skill == 0 || main_skill >= 32 || sub_skill == 0 || sub_skill >= 32)
        return false;
    std::lock_guard lock(mutex_);
    if (!active_.known || active_.job < 1 || active_.branch < 1 || active_.effective_level == 0)
        return false;
    const std::uint32_t mbit = 1u << main_skill;
    const std::uint32_t sbit = 1u << sub_skill;
    for (const auto& r : weapon_rules_) {
        if (r.job != active_.job || r.branch != active_.branch) continue;
        if (active_.effective_level < r.min_effective_level) continue;
        if (r.mode != WeaponRuleMode::Dual2H && r.mode != WeaponRuleMode::TwoHandShield) continue;
        if ((r.main_skill_mask & mbit) == 0 || (r.sub_skill_mask & sbit) == 0) continue;
        if (r.main_item_id != 0 && r.main_item_id != main_item_id) continue;
        if (r.sub_item_id != 0 && r.sub_item_id != sub_item_id) continue;
        return true;
    }
    return false;
}

void EngineState::record_local_equipped_weapons(std::uint16_t main_item_id, std::uint16_t main_skill,
                                                std::uint16_t sub_item_id, std::uint16_t sub_skill)
{
    std::lock_guard lock(mutex_);
    local_equip_main_item_id_ = main_item_id;
    local_equip_main_skill_ = main_skill;
    local_equip_sub_item_id_ = sub_item_id;
    local_equip_sub_skill_ = sub_skill;
}

void EngineState::begin_player_search()
{
    std::lock_guard lock(mutex_);
    search_souls_.clear();
}

void EngineState::record_search_soul(std::uint32_t id, std::uint8_t job, std::uint8_t branch)
{
    if (!id) return;
    std::lock_guard lock(mutex_);
    if (!branch || branch > 3 || !job || job > 22)
        search_souls_.erase(id);
    else
        search_souls_[id] = {job, branch};
}

std::uint8_t EngineState::player_menu_branch(std::uint32_t id, int job, bool search, std::uint64_t now_ms) const
{
    if (!enabled() || !id || job < 1 || job > 22) return 0;
    std::lock_guard lock(mutex_);
    if (id == active_.character_id) return active_.known && active_.job == job ? active_.branch : 0;
    if (search) {
        const auto row = search_souls_.find(id);
        return row != search_souls_.end() && row->second.job == job ? row->second.branch : 0;
    }
    const auto peer = peers_.find(id);
    if (peer == peers_.end() || peer->second.job != job || now_ms - peer->second.updated_ms > 120000u) return 0;
    return peer->second.branch;
}

void EngineState::upsert_peer_soul(std::uint32_t actor_id, std::uint8_t job, std::uint8_t branch,
                                   std::uint8_t effective_level, std::uint64_t now_ms)
{
    if (actor_id == 0 || job < 1 || job > 22 || branch > 3)
        return;
    std::lock_guard lock(mutex_);
    if (!branch) {
        peers_.erase(actor_id);
        bow_action_until_.erase(actor_id);
        return;
    }
    peers_[actor_id] = {actor_id, job, branch, effective_level, now_ms};
    if (peers_.size() > 128) {
        auto oldest = peers_.begin();
        for (auto it = peers_.begin(); it != peers_.end(); ++it) {
            if (it->second.updated_ms < oldest->second.updated_ms)
                oldest = it;
        }
        if (oldest != peers_.end() && oldest->first != actor_id) {
            bow_action_until_.erase(oldest->first);
            peers_.erase(oldest);
        }
    }
}

bool EngineState::authorizes_sub_main_namespace(std::uint32_t actor_id, std::uint16_t sub_model_id,
                                                std::uint64_t now_ms) const
{
    constexpr std::uint64_t kPeerTtlMs = 120000u;
    if (!enabled() || actor_id == 0 || sub_model_id == 0 || is_vanilla_shield_model_id(sub_model_id))
        return false;

    std::lock_guard lock(mutex_);
    if (weapon_rules_.empty())
        return false;

    const bool is_local = (active_.character_id != 0 && actor_id == active_.character_id);
    std::uint8_t job = 0, branch = 0, eff_level = 0;
    bool has_equipped_skills = false;
    std::uint16_t main_item_id = 0, main_skill = 0, sub_item_id = 0, sub_skill = 0;

    if (is_local) {
        if (!active_.known || active_.job < 1 || active_.branch < 1 || active_.effective_level == 0)
            return false;
        job = active_.job;
        branch = active_.branch;
        eff_level = active_.effective_level;
        main_item_id = local_equip_main_item_id_;
        main_skill   = local_equip_main_skill_;
        sub_item_id  = local_equip_sub_item_id_;
        sub_skill    = local_equip_sub_skill_;
        if (main_skill != 0 && sub_skill != 0) {
            has_equipped_skills = true;
        } else if (sub_model_id == 84u) {
            return false;
        }
    } else {
        if (sub_model_id == 84u)
            return false;
        const auto it = peers_.find(actor_id);
        if (it == peers_.end())
            return false;
        if (now_ms > it->second.updated_ms && (now_ms - it->second.updated_ms) > kPeerTtlMs)
            return false;
        job = it->second.job;
        branch = it->second.branch;
        eff_level = it->second.effective_level;
    }

    const std::uint32_t mbit = (main_skill > 0 && main_skill < 32u) ? (1u << main_skill) : 0u;
    const std::uint32_t sbit = (sub_skill > 0 && sub_skill < 32u) ? (1u << sub_skill) : 0u;
    for (const auto& r : weapon_rules_) {
        if (r.job != job || r.branch != branch) continue;
        if (eff_level < r.min_effective_level) continue;
        if (r.mode != WeaponRuleMode::Dual2H) continue;
        if (has_equipped_skills) {
            if ((r.main_skill_mask & mbit) == 0 || (r.sub_skill_mask & sbit) == 0) continue;
            if (r.main_item_id != 0 && r.main_item_id != main_item_id) continue;
            if (r.sub_item_id != 0 && r.sub_item_id != sub_item_id) continue;
        }
        return true;
    }
    return false;
}

bool EngineState::should_hide_weapon_slot(std::uint32_t actor_id, std::uint32_t equip_model_slot,
                                          std::uint64_t now_ms) const
{
    constexpr std::uint64_t kPeerTtlMs = 120000u;
    if (!enabled() || actor_id == 0 || (equip_model_slot != 6u && equip_model_slot != 7u))
        return false;

    std::lock_guard lock(mutex_);
    if (appearance_masks_.empty())
        return false;

    const bool is_local = (active_.character_id != 0 && actor_id == active_.character_id);
    std::uint8_t job = 0, branch = 0;
    if (is_local) {
        if (!active_.known || active_.job < 1 || active_.branch < 1)
            return false;
        job = active_.job;
        branch = active_.branch;
    } else {
        const auto it = peers_.find(actor_id);
        if (it == peers_.end())
            return false;
        if (now_ms > it->second.updated_ms && (now_ms - it->second.updated_ms) > kPeerTtlMs)
            return false;
        job = it->second.job;
        branch = it->second.branch;
    }

    for (const auto& m : appearance_masks_) {
        if (m.job != job || m.branch != branch)
            continue;
        if (equip_model_slot == 6u && m.hide_main)
            return true;
        if (equip_model_slot == 7u && m.hide_sub)
            return true;
    }
    return false;
}

bool EngineState::observe_ssma_packet(const std::uint8_t* data, std::size_t length, std::uint64_t now_ms)
{
    mastery::Snapshot parsed{};
    bool cleared = false;
    if (!mastery::parse_packet(data, length, now_ms, parsed, cleared)) {
        if (data != nullptr && length >= 8u && std::memcmp(data + 4, "SSMA", 4) == 0) {
            std::lock_guard lock(mutex_);
            mastery_ = {};
        }
        return false;
    }

    std::lock_guard lock(mutex_);
    if (cleared) {
        mastery_ = {};
        return true;
    }
    if (parsed.unlocked && !parsed.soul_key.empty()) {
        const auto it = key_to_job_branch_.find(parsed.soul_key);
        if (it != key_to_job_branch_.end()) {
            const std::uint8_t reg_job = static_cast<std::uint8_t>((it->second >> 8) & 0xFFu);
            const std::uint8_t reg_branch = static_cast<std::uint8_t>(it->second & 0xFFu);
            if (reg_job != parsed.job || reg_branch != parsed.branch) {
                mastery_ = {};
                return false;
            }
        }
    }
    mastery_ = std::move(parsed);
    return true;
}

mastery::Validation EngineState::validate_mastery_locked(std::uint64_t now_ms) const
{
    std::string_view expected_active_key;
    if (active_.known && active_.job >= 1u && active_.job <= 22u &&
        active_.branch >= 1u && active_.branch <= 3u) {
        const auto& entry = identities_[active_.job][active_.branch];
        if (entry.present && !entry.key.empty())
            expected_active_key = entry.key;
    }
    bool snap_in_registry = false;
    std::uint8_t reg_job = 0, reg_branch = 0;
    if (mastery_.valid && !mastery_.soul_key.empty()) {
        const auto it = key_to_job_branch_.find(mastery_.soul_key);
        if (it != key_to_job_branch_.end()) {
            snap_in_registry = true;
            reg_job = static_cast<std::uint8_t>((it->second >> 8) & 0xFFu);
            reg_branch = static_cast<std::uint8_t>(it->second & 0xFFu);
        }
    }
    return mastery::validate(
        mastery_, now_ms,
        active_.job, active_.branch, active_.effective_level, active_.known, confirmed_empty_soul_,
        expected_active_key, snap_in_registry, reg_job, reg_branch,
        equipment_tracker_.has_observed_equipment(),
        equipment_tracker_.slot_snapshot(0u),
        equipment_tracker_.slot_snapshot(1u));
}

mastery::Snapshot EngineState::mastery_snapshot() const
{
    std::lock_guard lock(mutex_);
    return mastery_;
}

mastery::Validation EngineState::validate_mastery(std::uint64_t now_ms) const
{
    if (!enabled())
        return {};
    std::lock_guard lock(mutex_);
    return validate_mastery_locked(now_ms);
}

bool EngineState::has_active_mastery_soul() const
{
    if (!enabled())
        return false;
    std::lock_guard lock(mutex_);
    return active_.known && active_.effective_level >= 10u &&
           mastery::is_mastery_soul(active_.job, active_.branch);
}

std::string EngineState::format_mastery_item_preview(const item_pages::Page& page,
                                                     const item_pages::Selection& selection,
                                                     std::uint64_t now_ms) const
{
    if (!enabled())
        return {};
    std::lock_guard lock(mutex_);
    const auto val = validate_mastery_locked(now_ms);
    return mastery::format_item_preview(
        page, selection, mastery_, val, active_.effective_level,
        equipment_tracker_.slot_snapshot(0u),
        equipment_tracker_.slot_snapshot(1u));
}

std::string EngineState::format_mastery_trait_help(std::uint64_t now_ms, std::string_view base_desc,
                                                   std::size_t max_chars) const
{
    if (!enabled())
        return {};
    std::lock_guard lock(mutex_);
    const auto val = validate_mastery_locked(now_ms);
    return mastery::format_trait_help(
        active_.job, active_.branch, active_.effective_level, active_.known,
        mastery_, val, base_desc, max_chars);
}

std::string EngineState::format_mastery_spell_help(std::uint16_t spell_id, std::uint64_t now_ms,
                                                   std::string_view base_desc, std::size_t max_chars) const
{
    if (!enabled())
        return {};
    std::lock_guard lock(mutex_);
    const auto val = validate_mastery_locked(now_ms);
    return mastery::format_spell_help(
        active_.job, active_.branch, active_.effective_level, active_.known,
        spell_id, mastery_, val, base_desc, max_chars);
}

bool EngineState::observe_oxhud_frame(std::string_view payload, std::uint64_t now_ms)
{
    if (payload.empty())
        return false;
    std::size_t pos = payload.find('|');
    const std::string soul = std::string(pos == std::string_view::npos ? payload : payload.substr(0, pos));
    if (soul.empty())
        return false;

    std::unordered_map<std::string, std::string> kv;
    while (pos != std::string_view::npos && pos + 1 < payload.size()) {
        const std::size_t next = payload.find('|', pos + 1);
        const std::string_view tok = (next == std::string_view::npos)
            ? payload.substr(pos + 1)
            : payload.substr(pos + 1, next - (pos + 1));
        const std::size_t eq = tok.find('=');
        if (eq != std::string_view::npos && eq > 0) {
            kv[std::string(tok.substr(0, eq))] = std::string(tok.substr(eq + 1));
        }
        pos = next;
    }

    std::lock_guard lock(mutex_);
    ++packets_oxhud_;
    hud_.soul_key = soul;
    hud_.kv = std::move(kv);
    hud_.updated_ms = now_ms;
    hud_.packet_count = packets_oxhud_;
    // If active Soul wasn't yet confirmed by 0x1FF/0x1FC, infer pair from registry safely.
    if (!active_.known && !confirmed_empty_soul_) {
        const auto it = key_to_job_branch_.find(normalize_soul_key(soul));
        if (it != key_to_job_branch_.end()) {
            const std::uint8_t j = static_cast<std::uint8_t>(it->second >> 8);
            const std::uint8_t b = static_cast<std::uint8_t>(it->second & 0xFFu);
            if (active_.job == 0 || active_.job == j) {
                active_.job = j;
                active_.branch = b;
                active_.known = true;
                reconcile_book_locked();
                active_.source = "oxhud";
                active_.updated_ms = now_ms;
            }
        }
    }
    return true;
}

bool EngineState::observe_oxbst_frame(std::string_view payload, std::uint64_t now_ms)
{
    std::lock_guard lock(mutex_);
    ++hud_.boost_packet_count;
    hud_.last_boost_payload = std::string(payload);
    hud_.updated_ms = now_ms;
    return true;
}

bool EngineState::observe_oxmob_frame(std::string_view payload, std::uint64_t now_ms)
{
    if (payload.empty())
        return false;
    const std::size_t p1 = payload.find('|');
    if (p1 == std::string_view::npos || p1 == 0)
        return false;
    std::uint32_t server_id = 0;
    const auto res = std::from_chars(payload.data(), payload.data() + p1, server_id);
    if (res.ec != std::errc{})
        return false;

    std::lock_guard lock(mutex_);
    ++packets_oxmob_;
    if (server_id == 0)
        return true;
    auto& entry = mobs_[server_id];
    entry.server_id = server_id;
    entry.payload = std::string(payload.substr(p1 + 1));
    entry.updated_ms = now_ms;
    ++entry.packet_count;
    if (mobs_.size() > 256) {
        // Bound memory cleanly by pruning the oldest record.
        auto oldest = mobs_.begin();
        for (auto it = mobs_.begin(); it != mobs_.end(); ++it) {
            if (it->second.updated_ms < oldest->second.updated_ms)
                oldest = it;
        }
        if (oldest != mobs_.end() && oldest->first != server_id)
            mobs_.erase(oldest);
    }
    return true;
}

void EngineState::note_packet_1ff() { std::lock_guard lock(mutex_); ++packets_1ff_; }
void EngineState::note_packet_1fc() { std::lock_guard lock(mutex_); ++packets_1fc_; }
void EngineState::note_packet_1fd() { std::lock_guard lock(mutex_); ++packets_1fd_; }
void EngineState::note_packet_1fe() { std::lock_guard lock(mutex_); ++packets_1fe_; }
void EngineState::note_oxtal_frame() { std::lock_guard lock(mutex_); ++packets_oxtal_; }
void EngineState::note_suppressed_chat_frame() { std::lock_guard lock(mutex_); ++suppressed_chat_frames_; }

HudSnapshot EngineState::hud_snapshot() const
{
    std::lock_guard lock(mutex_);
    return hud_;
}

bool EngineState::mob_status(std::uint32_t server_id, MobStatusSnapshot& out) const
{
    std::lock_guard lock(mutex_);
    const auto it = mobs_.find(server_id);
    if (it == mobs_.end())
        return false;
    out = it->second;
    return true;
}

std::vector<MobStatusSnapshot> EngineState::all_mob_statuses() const
{
    std::lock_guard lock(mutex_);
    std::vector<MobStatusSnapshot> out;
    out.reserve(mobs_.size());
    for (const auto& [id, snap] : mobs_)
        out.push_back(snap);
    return out;
}

std::uint32_t EngineState::tracked_mob_count() const
{
    std::lock_guard lock(mutex_);
    return static_cast<std::uint32_t>(mobs_.size());
}

void EngineState::set_hook_statuses(std::vector<HookStatus> hooks, std::uint32_t caps)
{
    {
        std::lock_guard lock(mutex_);
        hooks_ = std::move(hooks);
    }
    capabilities_.store(caps, std::memory_order_release);
}

void EngineState::increment_hook_hit(std::string_view id)
{
    std::lock_guard lock(mutex_);
    for (auto& h : hooks_) {
        if (h.id == id) {
            ++h.hit_count;
            return;
        }
    }
}

DiagnosticsSnapshot EngineState::diagnostics() const
{
    DiagnosticsSnapshot snap{};
    snap.enabled = enabled();
    snap.api_version = kNativeApiVersion;
    snap.capabilities = capabilities();
    snap.action_row_limit = action_row_limit();
    std::lock_guard lock(mutex_);
    snap.registry_soul_count = registry_soul_count_;
    snap.registry_hash = registry_hash_;
    snap.registry_source = registry_source_;
    snap.weapon_config_hash = weapon_config_hash_;
    snap.action_count = static_cast<std::uint32_t>(actions_.size());
    snap.action_generation = action_generation_;
    snap.visibility_count = static_cast<std::uint32_t>(visibility_.size());
    snap.weapon_rule_count = static_cast<std::uint32_t>(weapon_rules_.size());
    snap.packets_1ff = packets_1ff_;
    snap.packets_1fc = packets_1fc_;
    snap.packets_1fd = packets_1fd_;
    snap.packets_1fe = packets_1fe_;
    snap.packets_oxhud = packets_oxhud_;
    snap.packets_oxmob = packets_oxmob_;
    snap.packets_oxtal = packets_oxtal_;
    snap.suppressed_chat_frames = suppressed_chat_frames_;
    snap.active_soul = active_;
    snap.hooks = hooks_;
    snap.hooks_total = static_cast<std::uint32_t>(hooks_.size());
    for (const auto& h : hooks_) {
        if (h.installed)
            ++snap.hooks_installed;
    }
    return snap;
}

bool compute_crossed_back_weapon_matrix(const float* main_mat, const float* basis_mat,
                                        const float* origin_t, float back_depth_sep,
                                        float* out_mat) noexcept
{
    if (main_mat == nullptr || basis_mat == nullptr || out_mat == nullptr)
        return false;
    if (!std::isfinite(back_depth_sep))
        return false;

    auto dot3 = [](const float a[3], const float b[3]) noexcept -> float {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    auto cross3 = [](const float a[3], const float b[3], float out[3]) noexcept {
        out[0] = a[1] * b[2] - a[2] * b[1];
        out[1] = a[2] * b[0] - a[0] * b[2];
        out[2] = a[0] * b[1] - a[1] * b[0];
    };
    auto normalize3 = [](const float in[3], float out[3]) noexcept -> bool {
        if (!std::isfinite(in[0]) || !std::isfinite(in[1]) || !std::isfinite(in[2]))
            return false;
        const float len2 = in[0] * in[0] + in[1] * in[1] + in[2] * in[2];
        if (len2 < 1e-8f || !std::isfinite(len2))
            return false;
        const float inv = 1.0f / std::sqrt(len2);
        out[0] = in[0] * inv;
        out[1] = in[1] * inv;
        out[2] = in[2] * inv;
        return true;
    };

    // Runtime FFXiMain.dll character basis (root b0 / SK2 tag 0x01; verified identical across
    // all 7 playable race skeletons / 8 models):
    //   row0 (+0) = Character Right (+ux)
    //   row1 (+4) = Character Down (+uy)
    //   row2 (+8) = Character Back (+uz)
    float ux[3]{}, uy[3]{}, uz[3]{};
    if (!normalize3(basis_mat + 0, ux) || !normalize3(basis_mat + 4, uy) || !normalize3(basis_mat + 8, uz))
        return false;

    const float* t = main_mat + 12;
    const float* o = (origin_t != nullptr) ? origin_t : (basis_mat + 12);
    if (!std::isfinite(t[0]) || !std::isfinite(t[1]) || !std::isfinite(t[2]) ||
        !std::isfinite(o[0]) || !std::isfinite(o[1]) || !std::isfinite(o[2]))
        return false;

    // Orient uz strictly outward from the back (toward the holstered main weapon on the back).
    const float rel[3] = {t[0] - o[0], t[1] - o[1], t[2] - o[2]};
    if (dot3(rel, uz) < 0.0f) {
        uz[0] = -uz[0];
        uz[1] = -uz[1];
        uz[2] = -uz[2];
    }

    // Guaranteed right-handed in-plane rotation axis `k = normalize(ux x uy)` (character Back normal).
    float k_raw[3]{}, k[3]{};
    cross3(ux, uy, k_raw);
    if (!normalize3(k_raw, k))
        return false;

    // Pick the weapon bone basis row most aligned with the vertical spine axis (the diagonal shaft).
    int shaft_idx = 0;
    float best_abs_y = -1.0f;
    for (int r = 0; r < 3; ++r) {
        const float* row = main_mat + (r * 4);
        if (!std::isfinite(row[0]) || !std::isfinite(row[1]) || !std::isfinite(row[2]))
            return false;
        const float abs_y = std::fabs(dot3(row, uy));
        if (abs_y > best_abs_y) {
            best_abs_y = abs_y;
            shaft_idx = r;
        }
    }

    // Measure the in-plane diagonal angle `alpha = atan2(sx, sy)` of the downward-oriented shaft
    // and rotate ALL 3 weapon basis rows strictly in-plane around `k` by `theta = clamp(2*alpha, +-70 deg)`.
    // Because the rotation axis is `k` (Back normal), the Back-depth component of ALL 3 rows is
    // 100% preserved — eliminating side-view V-flare and forward head-clipping across weapon models.
    const float* shaft_row = main_mat + (shaft_idx * 4);
    float s[3] = {shaft_row[0], shaft_row[1], shaft_row[2]};
    if (dot3(s, uy) < 0.0f) {
        s[0] = -s[0];
        s[1] = -s[1];
        s[2] = -s[2];
    }
    const float sx = dot3(s, ux);
    const float sy = dot3(s, uy);
    constexpr float kMaxCrossAngleRad = 70.0f * 3.14159265358979323846f / 180.0f;
    float theta = 2.0f * std::atan2(sx, sy);
    if (theta > kMaxCrossAngleRad)
        theta = kMaxCrossAngleRad;
    else if (theta < -kMaxCrossAngleRad)
        theta = -kMaxCrossAngleRad;
    const float cos_t = std::cos(theta);
    const float sin_t = std::sin(theta);
    const float one_minus_c = 1.0f - cos_t;

    for (int r = 0; r < 3; ++r) {
        const float* row = main_mat + (r * 4);
        float* dst = out_mat + (r * 4);
        float kxv[3]{};
        cross3(k, row, kxv);
        const float kdv = dot3(k, row);
        dst[0] = row[0] * cos_t + kxv[0] * sin_t + k[0] * (kdv * one_minus_c);
        dst[1] = row[1] * cos_t + kxv[1] * sin_t + k[1] * (kdv * one_minus_c);
        dst[2] = row[2] * cos_t + kxv[2] * sin_t + k[2] * (kdv * one_minus_c);
        dst[3] = 0.0f;
    }

    // Mirror translation Left<->Right across ux (sagittal plane) and offset outward along +uz.
    const float dx = dot3(rel, ux);
    out_mat[12] = t[0] - (2.0f * dx) * ux[0] + back_depth_sep * uz[0];
    out_mat[13] = t[1] - (2.0f * dx) * ux[1] + back_depth_sep * uz[1];
    out_mat[14] = t[2] - (2.0f * dx) * ux[2] + back_depth_sep * uz[2];
    out_mat[15] = 1.0f;
    return true;
}

bool compute_local_rigid_delta(const float* target_mat, const float* ref_mat,
                               float* out_delta) noexcept
{
    if (target_mat == nullptr || ref_mat == nullptr || out_delta == nullptr)
        return false;

    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(target_mat[i]) || !std::isfinite(ref_mat[i]))
            return false;
    }

    // Invert ref_mat assuming orthogonal (possibly uniformly scaled) 3x3 rows + row3 translation.
    float inv_ref[16]{};
    for (int r = 0; r < 3; ++r) {
        const float* row = ref_mat + (r * 4);
        const float len2 = row[0] * row[0] + row[1] * row[1] + row[2] * row[2];
        if (len2 < 1e-8f || !std::isfinite(len2))
            return false;
        const float inv_len2 = 1.0f / len2;
        inv_ref[0 * 4 + r] = row[0] * inv_len2;
        inv_ref[1 * 4 + r] = row[1] * inv_len2;
        inv_ref[2 * 4 + r] = row[2] * inv_len2;
    }
    const float* t = ref_mat + 12;
    for (int c = 0; c < 3; ++c) {
        inv_ref[12 + c] = -(t[0] * inv_ref[0 * 4 + c] +
                            t[1] * inv_ref[1 * 4 + c] +
                            t[2] * inv_ref[2 * 4 + c]);
    }
    inv_ref[15] = 1.0f;

    return apply_local_rigid_delta(target_mat, inv_ref, out_delta);
}

bool apply_local_rigid_delta(const float* delta_mat, const float* ref_mat,
                             float* out_mat) noexcept
{
    if (delta_mat == nullptr || ref_mat == nullptr || out_mat == nullptr)
        return false;

    float tmp[16]{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += delta_mat[r * 4 + k] * ref_mat[k * 4 + c];
            }
            if (!std::isfinite(sum))
                return false;
            tmp[r * 4 + c] = sum;
        }
    }
    tmp[3] = 0.0f;
    tmp[7] = 0.0f;
    tmp[11] = 0.0f;
    tmp[15] = 1.0f;
    std::memcpy(out_mat, tmp, sizeof(tmp));
    return true;
}

EngineState& engine()
{
    static EngineState instance;
    return instance;
}

} // namespace vanacore::soulspire
