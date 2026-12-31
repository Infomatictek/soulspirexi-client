#pragma once

#include <cstdint>
#include <string_view>

namespace vanacore::soulspire::item_preview {

// Game thread only. Native details keep their own base pages and augment data.
bool enabled();
void on_frame(bool hooks_ready);
bool base_jobs(std::uint16_t id, unsigned& level, std::uint32_t& jobs);
bool rebuild(const char* details, std::uint8_t* rows, char& native_page);
void prepared(const char* details, std::uint8_t* rows, bool merged, unsigned limit, char& native_page);
bool flip(const char* details);
bool menu(const void* focused, int row, std::string_view layout);

// The original control still runs its update while the Soul page is visible.
struct Panel {
    const void* control = nullptr;
    const char* name = nullptr;
    const char* body = nullptr;
    char extra[256]{};
    char heading[96]{}, footer[64]{};
    int x = 0, y = 0, width = 0, height = 0;
    void draw() const;
};
Panel inspect(const void* control);

} // namespace vanacore::soulspire::item_preview
