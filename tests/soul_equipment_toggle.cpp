#include "../src/core/soulspire/equipment.hpp"
#include <cassert>
#include <set>

static bool native_chat;
bool vanacore::chat::input_line(bool& open, std::string&) {
    open = native_chat;
    return true;
}

int main() {
    using namespace vanacore::soulspire::equipment;
    std::set<unsigned> ids;
    Selection s;
    for (const auto& p : profiles) {
        assert(ids.insert(p.id).second);
        s.focus(p.id, 3, 2, 44);
        assert(s.row == &p && s.expanded);
        assert(s.active(p.level) && !s.active(p.level - 1));
        s.toggle();
        s.focus(p.id, 3, 2, 44);
        assert(!s.expanded);
        s.focus(p.id, 3, 1, 44);
        assert(!s.expanded);
        s.toggle();
        assert(s.expanded);
        assert(!s.active(99));
        s.focus(p.id, 3, 1, 45);
        assert(!s.expanded);
        s.focus(p.id, 3, 2, 45);
        assert(s.expanded);
        s.focus(0, 0, 0, 0);
        assert(!s.row && !s.expanded);
    }
    assert(ids.size() == 129);
    for (unsigned flags = 0; flags < 64; ++flags) {
        native_chat = (flags & 32) != 0;
        assert(shortcut(flags & 1, flags & 2, flags & 4, flags & 8, flags & 16) == (flags == 3));
    }
    pending_toggle.store(17594);
    assert(consume_toggle(17594) && !consume_toggle(17594));
    pending_toggle.store(17594);
    assert(!consume_toggle(17130) && !consume_toggle(17594));
    s.focus(17130, 3, 2, 1);
    s.toggle();
    s.focus(17594, 3, 2, 1);
    assert(s.expanded);
    s.focus(65535, 3, 2, 1);
    assert(!s.row);
}
