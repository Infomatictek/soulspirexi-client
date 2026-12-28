#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace vanacore::menu_dat {

constexpr std::size_t kPartSize = 61;
constexpr unsigned kLayoutChunk = 0x30, kSheetChunk = 0x31;

struct Span {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
};

inline Span chunk(const std::vector<std::uint8_t>& dat, unsigned type, const char* name)
{
    for (std::size_t at = 0; at + 16 <= dat.size();) {
        std::uint32_t info = 0;
        std::memcpy(&info, dat.data() + at + 4, 4);
        const std::size_t length = ((info >> 7) & 0x7FFFF) * 16;
        if (length < 16 || at + length > dat.size())
            break;
        if ((info & 0x7F) == type && length - 16 >= 16 && std::memcmp(dat.data() + at + 16, name, 16) == 0)
            return {dat.data() + at + 16, length - 16};
        at += length;
    }
    return {};
}

// Sprite `number`'s parts in a sheet's payload (count x 61 bytes); empty if it hasn't one
inline std::vector<std::uint8_t> sprite_parts(Span sheet, int number)
{
    std::size_t at = 16;
    if (number < 0 || at >= sheet.size)
        return {};
    at += 1 + 16 * static_cast<std::size_t>(sheet.data[at]);
    if (at + 2 > sheet.size || number >= (sheet.data[at] | sheet.data[at + 1] << 8))
        return {};
    at += 2;
    for (int s = 0; s < number && at < sheet.size; ++s)
        at += 1 + kPartSize * sheet.data[at];
    if (at >= sheet.size || at + 1 + kPartSize * sheet.data[at] > sheet.size)
        return {};
    return std::vector<std::uint8_t>(sheet.data + at + 1, sheet.data + at + 1 + kPartSize * sheet.data[at]);
}

} // namespace vanacore::menu_dat
