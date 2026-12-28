#pragma once

#include "../menu_dat.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>

namespace vanacore::soulspire::status {

constexpr char name[] = "menu    statcom2";
constexpr char sheet[] = "menu    sslevels";
using Byte = std::uint8_t;

inline int word(const Byte* p) { return p[0] | (p[1] << 8); }
inline void put(Byte* p, int n)
{
    p[0] = static_cast<Byte>(n);
    p[1] = static_cast<Byte>(n >> 8);
}

// Letters in an English button sprite, omitting the background and the shadow pass.
template<class Decode>
bool job_label(std::span<const Byte> parts, Decode decode)
{
    if (parts.size() % 61)
        return false;
    std::vector<std::pair<int, char>> letters;
    while (parts.size() >= 61) {
        const auto* p = parts.data();
        if (p[42] != 2 && !std::memcmp(p + 45, "font    font", 12)) {
            const char c = decode(word(p + 20), word(p + 22));
            if (c != ' ')
                letters.emplace_back(word(p), c);
        }
        parts = parts.subspan(61);
    }
    std::stable_sort(letters.begin(), letters.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string label;
    for (const auto& letter : letters)
        label += letter.second;
    return label == "JobLevels" || label == "JobLevel" || label == "JobLv." || label == "JobLvls.";
}

// As in Config, keep the title last. CreateDrawMenu can deactivate the final
// item of a titled window (hudwin.cpp). Keep every stock action at its original
// ID and link our new action immediately after Job Levels in both chains.
template<class Match>
int insert(std::span<const Byte> src, std::span<Byte> out, Match matches)
{
    if (src.size() < 32 || std::memcmp(src.data(), name, 16) || src[16] != 1)
        return 0;
    const int count = src[17];
    if (count < 2 || count > 15)
        return 0;
    std::size_t pos[17]{};
    std::size_t end = 32;
    for (int i = 0; i <= count; ++i) {
        if (end + 32 > src.size())
            return 0;
        const auto* block = src.data() + end;
        const int size = word(block);
        const int sprites = block[i ? 0x1B : 0x14];
        if (size % 16 || size < 32 + 20 * sprites || end + size > src.size() || (i && word(block + 18) != i))
            return 0;
        pos[i] = end;
        end += size;
    }
    if (end + 64 > out.size())
        return 0;
    const auto* window = src.data() + pos[0];
    bool title = true;
    for (int j = 0; j < 6; ++j)
        title &= src[pos[count] + 21 + j] == 255;
    const int rows = count - (title ? 1 : 0);
    if (rows < 2 || rows >= 15 || !window[20] || word(window + 32) != 0 ||
        std::memcmp(window + 36, "menu    comwin", 14) || word(window + 34) != rows - 1 ||
        word(window + 12) > 1024)
        return 0;
    int job = 0;
    for (int i = 1; i <= rows; ++i) {
        const auto* button = src.data() + pos[i];
        if (!button[27] || word(button + 10) != 88 || word(button + 12) != 16 ||
            word(button + 4) > 1024 || word(button + 2) != word(src.data() + pos[1] + 2))
            return 0;
        if (matches(reinterpret_cast<const char*>(button + 36), word(button + 34))) {
            if (job)
                return 0;
            job = i;
        }
    }
    if (!job)
        return 0;
    const auto* anchor = src.data() + pos[job];
    const int below = anchor[24];
    if (below < 1 || below > rows || below == job || anchor[22] != below)
        return 0;
    const auto* next = src.data() + pos[below];
    const int y = word(anchor + 4);
    if (next[21] != job || next[23] != job || (word(next + 4) != y + 16 && word(next + 4) >= y))
        return 0;

    const auto id = static_cast<Byte>(rows + 1);
    auto* p = out.data();
    const auto insertion = title ? pos[count] : end;
    std::memcpy(p, src.data(), insertion);
    if (title) {
        auto* tab = p + insertion + 64;
        std::memcpy(tab, src.data() + insertion, end - insertion);
        put(tab + 18, count + 1);
    }
    p[17]++;
    put(p + pos[0] + 12, word(window + 12) + 16);
    put(p + pos[0] + 34, rows); // next comwin frame, one more button well
    for (int i = 1; i <= rows; ++i) {
        auto* top = p + pos[i] + 4;
        if (word(top) > y)
            put(top, word(top) + 16);
    }
    p[pos[job] + 22] = p[pos[job] + 24] = id;
    p[pos[below] + 21] = p[pos[below] + 23] = id;
    auto* item = p + insertion;
    std::memset(item, 0, 64);
    put(item, 64);
    put(item + 2, word(anchor + 2));
    put(item + 4, y + 16);
    put(item + 10, 88);
    put(item + 12, 16);
    put(item + 18, id);
    item[21] = item[23] = static_cast<Byte>(job);
    item[22] = item[24] = static_cast<Byte>(below);
    item[25] = item[26] = id;
    item[27] = 1;
    item[29] = item[30] = 2;
    std::memcpy(item + 36, sheet, 16);
    std::memcpy(item + 52, "-1\0-1", 6);
    return id;
}

template<class Decode>
int extend(std::span<const Byte> src, std::span<Byte> out, const std::vector<Byte>& dat, Decode decode)
{
    // The parser localizes the frame sheet suffix in the live resource.
    // All other bytes must describe the exact layout whose labels we decode.
    const auto layout = menu_dat::chunk(dat, menu_dat::kLayoutChunk, name);
    constexpr std::size_t suffix = 32 + 36 + 14;
    if (layout.size != src.size() || src.size() < suffix + 2 ||
        std::memcmp(src.data(), layout.data, suffix) ||
        std::memcmp(src.data() + suffix + 2, layout.data + suffix + 2, src.size() - suffix - 2))
        return 0;
    return insert(src, out, [&](const char* texture, int sprite) {
        const auto parts = menu_dat::sprite_parts(menu_dat::chunk(dat, menu_dat::kSheetChunk, texture), sprite);
        return job_label(parts, decode);
    });
}

} // namespace vanacore::soulspire::status
