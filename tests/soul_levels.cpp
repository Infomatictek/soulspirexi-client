#include "../src/core/soulspire/levels.hpp"
#include "../src/core/soulspire/experience.hpp"
#include "../src/core/soulspire/status_layout.hpp"
#include "../src/core/menufont.hpp"

#ifdef NDEBUG
#error Soul Levels tests require assertions
#endif
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace vanacore;
using namespace vanacore::soulspire;
using namespace vanacore::soulspire::status;

static void experience_display()
{
    experience::Balance xp;
    std::array<std::uint8_t, 0x70> packet{};
    auto update = [&](unsigned level, unsigned current, unsigned required, unsigned marker) {
        packet[12] = 3;
        packet[13] = static_cast<Byte>(level);
        packet[16] = static_cast<Byte>(current);
        packet[17] = static_cast<Byte>(current >> 8);
        packet[18] = static_cast<Byte>(required);
        packet[19] = static_cast<Byte>(required >> 8);
        packet[0x67] = static_cast<Byte>(marker);
        xp.observe(0x061, packet.data(), packet.size());
    };
    update(10, 27, 2600, 0); // older server
    assert(!xp.required);
    update(10, 27, 2600, 50);
    assert(xp.current == 1350 && xp.required == 130000 && xp.matches(3, 10, 27, 2600));
    assert(!xp.matches(1, 10, 27, 2600) && !xp.matches(3, 10, 26, 2600));
    assert(!xp.matches(3, 9, 27, 2600) && !xp.matches(3, 10, 27, 2800));
    update(8, 41999, 42000, 50); // synced Soul
    assert(xp.level == 8 && xp.current == 2099950 && xp.required == 2100000);
    xp.observe(0x02D, nullptr, 0);
    assert(xp.current == 2099950);
    xp.observe(0x00B, nullptr, 0);
    assert(!xp.required);
    update(10, 0, 2600, 50);
    assert(xp.required == 130000);
    xp.observe(0x061, packet.data(), 20);
    assert(!xp.required);
    update(10, 0, 2600, 50);
    xp.observe(0x00A, nullptr, 0);
    assert(!xp.required);
    update(75, 0, 44000, 1);
    assert(!xp.required);
    update(74, 42000, 42000, 50);
    assert(!xp.required);
    update(9, 1, 2400, 0);
    assert(!xp.required);
}

static void protocol()
{
    for (auto detail : {"menu    profile ", "menu    joblevel", "menu    masterle", "menu    btlskill",
                        "menu    mgcskill", "menu    trdskill"})
        assert(levels::status_detail(detail));
    for (auto other : {"menu    statcom2", "menu    persona ", "menu    level   ", "menu    equip   ",
                       "menu    automato", "menu    bluequip", "menu    mp_cstm ", "menu    merit1  ",
                       "menu    evitem  ", "menu    ut_menu ", "menu    money   ", "menu    profile", "menu    joblevel ", ""})
        assert(!levels::status_detail(other));

    levels::Panel p;
    const auto request = levels::request(0x1234);
    assert(request[0] == 31 && request[1] == 9 && request[8] == 1 && request[9] == 11);
    assert(request[10] == 0x34 && request[11] == 0x12);
    assert(p.input(3, 42, 22) && p.input(4, 42, 22) && p.state == p.closed);
    assert(p.input(5, 0, 22) && p.state == p.closed);
    // Down from Job Levels opens the native preview without Confirm.
    assert(p.input(1, 42, 22) && p.page == 4 && p.due(0));
    p.highlight(42, 22);
    assert(p.sequence == 1 && !p.due(1));
    assert(p.input(3, 42, 22) && p.input(5, 42, 22) && p.page == 4);
    auto send = [&](const std::string& body, int missing = 0) {
        auto bytes = levels::request(1);
        std::vector<Byte> reply(bytes.begin(), bytes.begin() + 12);
        reply[9] = 0;
        reply[10] = static_cast<Byte>(body.size());
        reply.insert(reply.end(), body.begin(), body.end());
        return p.receive(reply.data(), reply.size() - missing);
    };
    std::string data = "2107530";
    for (int i = 1; i < 21; ++i)
        data += "0000000";
    const std::string prefix = "SSLEVELS|42|1|";
    assert(!send("META|123456789"));
    assert(send("SSLEVELS|43|1|unavailable") && send("SSLEVELS|42|2|unavailable"));
    assert(send(prefix + data + "1101010", 1));
    for (const auto* bad : {"01010", "1101076", "2100010", "3101009", "4101010", "1101a10"})
        assert(send(prefix + data + bad) && !p.rows[0].equipped && p.state == p.loading);
    assert(send(prefix + data + "3101075") && p.state == p.ready);
    assert(p.rows[0].equipped == 2 && p.rows[0].level[1] == 75 && p.rows[21].level[2] == 75);
    assert(p.input(3, 42, 22) && p.page == 0);
    p.highlight(42, 22);
    assert(p.state == p.ready && p.page == 0 && p.sequence == 1);
    assert(p.input(1, 42, 22) && p.input(2, 42, 22) && !p.input(8, 42, 22));
    assert(p.state == p.ready && p.page == 0 && p.sequence == 1);
    assert(p.input(4, 42, 22) && p.page == 4);
    assert(p.input(5, 42, 22) && p.page == 0);
    assert(!p.input(6, 42, 22) && p.state == p.closed && !p.rows[0].equipped);
    assert(send(prefix + data + "3101075") && p.state == p.closed);
    assert(p.input(2, 43, 1) && !p.due(500) && p.due(1200));
    assert(send(prefix + data + "3101075") && p.state == p.loading);
    assert(send("SSLEVELS|43|2|unavailable") && !p.due(4000) && p.state == p.unavailable);
    p.highlight(43, 1);
    assert(p.input(3, 43, 1) && p.page == 0 && p.state == p.unavailable);
    p.close();
    p.highlight(42, 5); // mouse hover or returning with this row already selected
    assert(p.state == p.loading && p.due(5000) && p.due(6200) && !p.due(9200) && p.state == p.timeout);
    p.highlight(42, 5);
    assert(p.input(1, 42, 5) && p.input(4, 42, 5) && p.state == p.timeout);
    assert(p.input(5, 42, 5) && p.due(9201));
    assert(p.due(10401));
    assert(send("SSLEVELS|42|4|" + data + "3101075") && p.state == p.ready);
    p.highlight(77, 11);
    assert(p.owner == 77 && p.state == p.loading && p.page == 2 && !p.rows[0].equipped);
    p.close();
    p.sequence = 65535;
    assert(p.input(5, 42, 23) && p.page == 0 && p.sequence == 1);
    assert(!p.due(11600) && p.due(11601));
    assert(p.input(5, 77, 0) && p.state == p.loading && p.owner == 77 && p.page == 0);
    p.highlight(0, 0);
    assert(p.state == p.closed && !p.owner && !p.due(18000));
    p.highlight(81, 6);
    assert(p.owner == 81 && p.page == 1 && p.due(18000));
}

static char decode(int u, int v)
{
    for (const auto& glyph : menufont::kGlyphs)
        if (glyph.u == u && glyph.v == v)
            return glyph.c;
    return 0;
}

// Titled menus mark the final item inactive at creation (see hudwin.cpp).
// Walk the actual block order as the cursor does, including the wrap around.
static void check_navigation(std::span<const Byte> data, int soul)
{
    const int title = data[17];
    assert(soul > 0 && soul + 1 == title);
    const Byte* items[17]{};
    std::size_t offset = 32;
    for (int i = 0; i <= title; ++i) {
        assert(offset + 32 <= data.size());
        items[i] = data.data() + offset;
        assert(!i || word(items[i] + 18) == i);
        offset += word(items[i]);
        assert(offset <= data.size());
    }
    for (int k = 21; k <= 26; ++k)
        assert(items[title][k] == 255);
    assert(!std::memcmp(items[soul] + 36, sheet, 16));
    for (int link : {21, 22, 23, 24}) {
        int current = soul;
        bool visited[17]{};
        for (int step = 1; step < title; ++step) {
            assert(!visited[current]);
            visited[current] = true;
            const int next = items[current][link];
            assert(next > 0 && next < title);
            const int reverse = link % 2 ? link + 1 : link - 1;
            assert(items[next][reverse] == current);
            current = next;
        }
        assert(current == soul);
    }
}

static void layout()
{
    std::vector<Byte> parts;
    for (int shadow : {2, 0}) {
        for (char c : std::string("JobLevels")) {
            const auto* g = menufont::glyph(c);
            const auto n = parts.size();
            parts.resize(n + 61);
            put(&parts[n + 20], g->u);
            put(&parts[n + 22], g->v);
            parts[n + 42] = static_cast<Byte>(shadow);
            std::memcpy(&parts[n + 45], "font    font    ", 16);
        }
    }
    assert(job_label(parts, decode));
    const auto glyphs = parts;
    parts.pop_back();
    assert(!job_label(parts, decode));
    std::vector<Byte> raw(32 + 14 * 64), out(raw.size() + 64);
    std::memcpy(raw.data(), name, 16);
    raw[16] = 1;
    raw[17] = 13;
    auto block = [](auto& data, int i) { return data.data() + 32 + i * 64; };
    auto* w = block(raw, 0);
    put(w, 64);
    put(w + 12, 202);
    w[20] = 1;
    put(w + 34, 11);
    std::memcpy(w + 36, "menu    comwin  ", 16);
    for (int i = 1; i <= 13; ++i) {
        auto* b = block(raw, i);
        put(b, 64);
        put(b + 2, 16);
        put(b + 4, 6 + (i - 1) * 16);
        put(b + 10, 88);
        put(b + 12, 16);
        put(b + 18, i);
        b[21] = b[23] = static_cast<Byte>(i == 1 ? 12 : i - 1);
        b[22] = b[24] = static_cast<Byte>(i == 12 ? 1 : i + 1);
        b[27] = 1;
        put(b + 34, i + 200);
    }
    std::memset(block(raw, 13) + 21, 255, 6);
    const auto match = [](const char*, int sprite) { return sprite == 203; };
    for (std::size_t n = 0; n < raw.size(); ++n)
        assert(!insert({raw.data(), n}, out, match));
    assert(!insert(raw, out, [](const char*, int) { return true; }));
    assert(insert(raw, out, match) == 13);
    assert(out[17] == 14 && word(block(out, 0) + 12) == 218 && word(block(out, 0) + 34) == 12);
    assert(block(out, 3)[24] == 13 && block(out, 4)[23] == 13);
    assert(block(out, 13)[23] == 3 && block(out, 13)[24] == 4 && word(block(out, 13) + 18) == 13);
    assert(word(block(out, 13) + 4) == 54 && word(block(out, 4) + 4) == 70);
    assert(!std::memcmp(block(out, 13) + 36, sheet, 16));
    for (int i = 1; i <= 12; ++i)
        assert(word(block(out, i) + 18) == i && word(block(out, i) + 34) == 200 + i);
    check_navigation(out, 13);
    auto title = std::array<Byte, 64>{};
    std::memcpy(title.data(), block(raw, 13), title.size());
    put(title.data() + 18, 14);
    assert(!std::memcmp(title.data(), block(out, 14), title.size()));
    assert(insert(raw, out, [](const char*, int sprite) { return sprite == 212; }) == 13);
    assert(block(out, 12)[24] == 13 && block(out, 13)[24] == 1 && block(out, 1)[23] == 13);

    // Two synthetic DAT chunks, with Job Levels on sprite 203.
    std::vector<Byte> dat;
    auto add_chunk = [&](unsigned kind, const std::vector<Byte>& payload) {
        const auto n = dat.size();
        const auto size = (payload.size() + 31) / 16 * 16;
        dat.resize(n + size);
        const auto info = static_cast<std::uint32_t>(size / 16 * 128 + kind);
        std::memcpy(dat.data() + n + 4, &info, 4);
        std::memcpy(dat.data() + n + 16, payload.data(), payload.size());
    };
    add_chunk(menu_dat::kLayoutChunk, raw);
    std::vector<Byte> sprites(19 + 204);
    put(sprites.data() + 17, 204);
    sprites.back() = static_cast<Byte>(glyphs.size() / 61);
    sprites.insert(sprites.end(), glyphs.begin(), glyphs.end());
    add_chunk(menu_dat::kSheetChunk, sprites);
    assert(extend(raw, out, dat, decode) == 13);
    w[50] = 'e';
    w[51] = 'n';
    assert(extend(raw, out, dat, decode) == 13);
    block(raw, 3)[34]++;
    assert(!extend(raw, out, dat, decode));
    block(raw, 3)[34]--;
    dat.pop_back();
    assert(!extend(raw, out, dat, decode));
    raw[17] = 12;
    assert(insert(raw, out, match) == 13 && out[17] == 13);
    block(raw, 3)[24] = 255;
    assert(!insert(raw, out, match));
}

int main(int argc, char** argv)
{
    experience_display();
    protocol();
    layout();
    std::cout << "Soul Levels protocol, navigation and layout tests passed\n";
    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        std::vector<Byte> dat(std::istreambuf_iterator<char>{file}, {});
        const auto src = menu_dat::chunk(dat, menu_dat::kLayoutChunk, name);
        std::array<Byte, 4096> out{};
        int id = extend({src.data, src.size}, out, dat, decode);
        std::cout << "Installed Status layout bytes " << src.size << ", Soul Levels item " << id << "\n";
        check_navigation(out, id);
        std::cout << "Status cursor reached every selectable row in both directions\n";
    }
}
