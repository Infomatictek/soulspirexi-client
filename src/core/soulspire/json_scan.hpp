#pragma once

#include <charconv>
#include <cstdint>
#include <cstring>
#include <string>

namespace vanacore::soulspire {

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

} // namespace vanacore::soulspire
