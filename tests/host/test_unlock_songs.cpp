#include "game/unlock_songs.hpp"
#include <array>
#include <cassert>
#include <cstdio>

namespace {
using namespace gohan::game;
using namespace gohan::game::unlock_songs;
struct Save {
    std::array<std::uint32_t, 16> before{};
    Flags flags{};
    std::array<std::uint32_t, 16> after{};
};
Save save[4];
Owner owner{1, 2, 3, 4, 5, 1, 6, 7};
bool available = true, refuse = false, mismatch = false, switchAfter = false, reservedAfter = false;
unsigned writes = 0;
Owner Read() {
    if (!available) return {};
    auto snapshot = owner;
    snapshot.flags = save[owner.slot].flags;
    return snapshot;
}
bool Write(const Owner &current, const Flags &flags) {
    if (refuse || Read() != current) return false;
    ++writes;
    save[owner.slot].flags = flags;
    if (mismatch && writes == 1) save[owner.slot].flags[0] ^= 1u;
    if (reservedAfter && writes == 1) save[owner.slot].flags[2] ^= 0x80000000u;
    if (switchAfter) ++owner.player;
    return true;
}
const Access access{Read, Write};
}
int main() {
    for (auto &p : save) {
        p.before.fill(0x12345678);
        p.after.fill(0x87654321);
    }
    const auto untouched = save[0];
    for (unsigned reserved = 0; reserved < 32; ++reserved) {
        auto &flags = save[owner.slot].flags;
        flags = {0x10101010, 0x55555555, reserved << 27 | 0x101};
        const auto initial = flags;
        const auto confirmed = Read();
        // 選択時点や取消では何も書かない。
        writes = 0;
        assert(confirmed && flags == initial && writes == 0);
        // 選択時の値が別の状態になっていたら拒否する。
        flags[0] ^= 1;
        assert(ApplyWith(confirmed, true, access) == Result::NotReady && writes == 0);
        flags = initial;
        assert(ApplyWith(confirmed, true, access) == Result::Ok && writes == 1);
        for (unsigned i = 0; i < SongCount; ++i) assert(Registered(flags, i));
        assert(!Registered(flags, 91) && !Registered(flags, 96));
        assert(flags[2] == (reserved << 27 | Masks[2]));
        assert(ApplyWith(Read(), true, access) == Result::Ok && writes == 1);
        // 全消去は曲のビットだけ、再実行でも同じ。
        const auto registered = Read();
        assert(ApplyWith(registered, false, access) == Result::Ok && writes == 2);
        for (unsigned i = 0; i < SongCount; ++i) assert(!Registered(flags, i));
        assert(flags[0] == 0 && flags[1] == 0 && flags[2] == reserved << 27);
        assert(ApplyWith(Read(), false, access) == Result::Ok && writes == 2);
        assert(save[owner.slot].before == untouched.before && save[owner.slot].after == untouched.after);
    }

    save[owner.slot].flags = {1, 2, 0xE0000004};
    const auto selected = Read();
    const auto initial = owner;
    writes = 0;

    // どの本人・場面の印が変わっても決定は無効。
    for (unsigned which = 0; which < 9; ++which) {
        owner = initial;
        switch (which) {
        case 0: ++owner.garden; break;
        case 1: ++owner.player; break;
        case 2: ++owner.net; break;
        case 3: ++owner.scene; break;
        case 4: ++owner.actor; break;
        case 5: ++owner.slot; break;
        case 6: ++owner.playerId; break;
        case 7: ++owner.townId; break;
        case 8: available = false; break;
        }
        assert(ApplyWith(selected, true, access) == Result::NotReady && writes == 0);
        available = true;
    }
    owner = initial;
    assert(ApplyWith({}, true, access) == Result::NotReady);
    assert(ApplyWith(selected, true, {}) == Result::NotReady);
    refuse = true;
    assert(ApplyWith(selected, true, access) == Result::Failed && writes == 0);
    refuse = false;
    assert(Read() == selected);
    mismatch = true;
    assert(ApplyWith(selected, true, access) == Result::Failed && writes == 2);
    assert(Read() == selected); // 同じ本人なら元に戻す。
    mismatch = false;
    writes = 0;
    switchAfter = true;
    assert(ApplyWith(selected, true, access) == Result::Failed && writes == 1);
    // 別の本人が現れた時は巻き戻しの書込もしない。
    switchAfter = false;
    owner = initial;
    save[owner.slot].flags = selected.flags;

    writes = 0;
    reservedAfter = true;
    assert(ApplyWith(selected, true, access) == Result::Failed && writes == 1);
    // 対象外ビットに新しい変化を観測した時も、強制的に書き戻さない。
    assert((Read().flags[2] & ~Masks[2]) != (selected.flags[2] & ~Masks[2]));
    for (unsigned i : {0u, 2u, 3u}) {
        assert(save[i].flags == untouched.flags);
        assert(save[i].before == untouched.before && save[i].after == untouched.after);
    }
    std::puts("songs: 91 bits, 32 reserved combinations, stale-owner/scene/state rejection and rollback: OK");
}
