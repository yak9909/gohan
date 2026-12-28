#include "game/player_call.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace gohan::game::player_call;
namespace {
Snapshot Sample(unsigned own, unsigned room = 0) {
    Snapshot s;
    s.net = 8; s.scene = 16; s.own = own; s.room = room; s.xyz = { 16.25f, 30.0f, -10.5f };
    for (unsigned i = 0; i < Slots; ++i) s.people[i] = {1000 + i, std::uint16_t(i + 1), 12, {}};
    return s;
}
void Selection() {
    for (unsigned own = 0; own < Slots; ++own) for (unsigned target = 0; target < Slots; ++target) {
        auto selected = Sample(own), now = selected;
        assert(Eligible(selected, target) == (own != target));
        assert(SameSelection(selected, now, target) == (own != target));
        if (own == target) continue;
        now.xyz[0] = 24; assert(SameSelection(selected, now, target)); // 決めた時の位置
        now.people[target].actor = 0; assert(!SameSelection(selected, now, target));
        now = selected; ++now.people[target].player; assert(!SameSelection(selected, now, target));
        now = selected; ++now.people[target].town; assert(!SameSelection(selected, now, target));
        now = selected; ++now.people[own].actor; assert(!SameSelection(selected, now, target));
        now = selected; ++now.room; assert(!SameSelection(selected, now, target));
        now = selected; ++now.scene; assert(!SameSelection(selected, now, target));
        now = selected; ++now.net; assert(!SameSelection(selected, now, target));
        now = selected; now.own = target; assert(!SameSelection(selected, now, target));
        now = selected; now.people[target].actor = now.people[own].actor; assert(!Eligible(now, target));
        now = selected; now.xyz[2] = std::nanf(""); assert(!Eligible(now, target));
    }
    assert(!Eligible(Sample(Slots), 1));
    assert(!Eligible(Sample(0), Slots));
}
void Packets() {
    for (unsigned room : {0u, 5u, 0xA3u}) for (unsigned own = 0; own < Slots; ++own) for (unsigned target = 0; target < Slots; ++target) {
        auto s = Sample(own, room);
        Packet p; p.fill(0xA5); p[0] = std::uint8_t(room); p[8] = 255;
        Record r; r.fill(0x77);
        bool ok = BuildRecord(s, target, p, r);
        assert(ok == (target != own));
        if (!ok) { assert(r[0] == 0x77); continue; }
        assert(r[0] == 0x33 + target && r[1] == 38 && !r[2]);
        assert(r[3] == target << 2 && r[4] == room && r[5] == target);
        const auto *b = r.data() + HeaderBytes;
        assert(b[0] == room && b[1] == 0x34 && b[2] == 65 && !b[3] && b[4] == 214 && b[5] == 255);
        assert(b[6] == 0xA5 && b[7] == 0xA5 && b[8] == 0 && b[14] == 1);
        for (unsigned i = 15; i < StateBytes; ++i) assert(!b[i]);
        assert(p[8] == 255 && p[1] == 0xA5); // 元は変えない
        ++p[0]; assert(!BuildRecord(s, target, p, r));
        --p[0]; s.xyz[0] = 8192.0f; assert(!BuildRecord(s, target, p, r));
        s.xyz[0] = -8192.0f; assert(BuildRecord(s, target, p, r));
    }
}
void Queue() {
    const std::uintptr_t base = 0x1000, tail = base + QueueBytes - Record{}.size();
    assert(CanAppend({base, base, base, false}));
    assert(CanAppend({base, tail, tail, false}));
    assert(!CanAppend({base, tail + 1, tail + 1, false}));
    assert(!CanAppend({base, tail, tail + 1, false}));
    assert(!CanAppend({base, tail, tail, true}));
    assert(!CanAppend({base, base - 1, base - 1, false}));
    assert(!CanAppend({0, 0, 0, false}));
    const auto max = std::numeric_limits<std::uintptr_t>::max();
    assert(!CanAppend({max, max, max, false}));
}
}
int main() {
    Selection(); Packets(); Queue();
    std::puts("player_call OK");
}
