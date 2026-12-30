#include "game/unlock_catalog.hpp"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <array>

using namespace gohan::game;
using namespace gohan::game::unlock_catalog;

namespace {
struct Resident {
    std::array<std::uint8_t, 0x6C20> before{};
    Words flags{};
    std::array<std::uint8_t, 0xA400 - 0x6C20 - sizeof(Words)> after{};
    bool operator==(const Resident &) const = default;
};
static_assert(offsetof(Resident, flags) == 0x6C20);
static_assert(sizeof(Resident) == 0xA400);
struct Access {
    std::array<Resident, 4> &people;
    Owner *current;
    mutable unsigned calls = 0, reads = 0, writes = 0;
    mutable int fail_read = -1, fail_write = -1, spoil = -1;
    mutable bool change_owner = false;
    Owner capture() const {
        ++calls;
        auto out = *current;
        if (change_owner && calls >= 2) ++out.player_id;
        return out;
    }
    bool read(const Owner &owner, unsigned i, std::uint32_t &value) const {
        if (int(i) == fail_read) return false;
        ++reads; value = people[owner.slot].flags[i];
        if (int(i) == spoil && writes) value ^= 2;
        return true;
    }
    bool write(const Owner &owner, unsigned i, std::uint32_t value) const {
        assert(Masks[i] && owner == *current && i < WordCount);
        if (int(i) == fail_write) { fail_write = -1; return false; }
        ++writes; people[owner.slot].flags[i] = value;
        return true;
    }
};
// 製品の Mask と独立に、一次表の連続区間の期待値を照合。
bool Expected(unsigned id) {
    return (id >= 0x212B && id <= 0x2185) || (id >= 0x223F && id <= 0x2281) ||
        (id >= 0x234C && id <= 0x2492) || (id >= 0x2495 && id <= 0x26EC) ||
        (id >= 0x26F8 && id <= 0x292E) || (id >= 0x295C && id <= 0x30CB) ||
        (id >= 0x3130 && id <= 0x3172);
}
}
int main() {
    unsigned covered = 0, words = 0;
    for (unsigned i = 0; i < WordCount; ++i) {
        if (Masks[i]) ++words;
        for (unsigned j = 0; j < 32; ++j) {
            const bool bit = Masks[i] & (std::uint32_t(1) << j);
            assert(bit == Expected(0x2000 + i * 32 + j));
            if (bit) ++covered;
        }
    }
    assert(covered == 3623 && words == 120);
    std::array<Resident, 4> residents{};
    for (unsigned k = 0; k < 4; ++k) {
        auto &r = residents[k];
        for (unsigned i = 0; i < r.before.size(); ++i) r.before[i] = std::uint8_t(i * 17 + k);
        for (unsigned i = 0; i < r.after.size(); ++i) r.after[i] = std::uint8_t(i * 31 + k);
        for (unsigned i = 0; i < WordCount; ++i) r.flags[i] = (i + k + 1) * 0x1234567u;
    }
    const auto before = residents;
    Owner own{1, 2, 3, 4, 5, 12, 34, 2};
    Access access{residents, &own};
    assert(bool(own) && !bool(Owner{}));
    assert(access.capture() == own && residents == before); // 確認表示と取消
    assert(UnlockWith(Owner{}, access) == Result::NotReady && residents == before);
    for (unsigned n = 0; n < 8; ++n) {
        auto other = own;
        switch (n) {
            case 0: ++other.garden; break;
            case 1: ++other.save; break;
            case 2: ++other.scene; break;
            case 3: ++other.actor; break;
            case 4: ++other.net; break;
            case 5: ++other.player_id; break;
            case 6: ++other.town_id; break;
            case 7: other.slot = 1; break;
        }
        assert(UnlockWith(other, access) == Result::NotReady && residents == before);
    }
    access.calls = 0; access.change_owner = true;
    assert(UnlockWith(own, access) == Result::NotReady && residents == before);
    access.change_owner = false;
    access.fail_read = 20;
    assert(UnlockWith(own, access) == Result::NotReady && residents == before);
    access.fail_read = -1;
    access.fail_write = 40;
    assert(UnlockWith(own, access) == Result::Failed && residents == before);
    access.spoil = 60;
    // 試験中の読み戻し代役が異なる値を返した時、実欄は元へ戻る。
    access.writes = 0;
    assert(UnlockWith(own, access) == Result::Failed && residents == before);
    access.spoil = -1;
    access.writes = 0;
    assert(UnlockWith(own, access) == Result::Ok);
    assert(access.writes > 0 && access.writes <= 120);
    for (unsigned k = 0; k < 4; ++k) {
        if (k != own.slot) { assert(residents[k] == before[k]); continue; }
        const auto &r = residents[k];
        assert(r.before == before[k].before && r.after == before[k].after);
        for (unsigned i = 0; i < WordCount; ++i)
            assert(r.flags[i] == (before[k].flags[i] | Masks[i]));
    }
    const auto filled = residents;
    access.writes = 0;
    assert(UnlockWith(own, access) == Result::Ok && access.writes == 0 && filled == residents);
    std::puts("catalog unlock: 3623 ids, 120 words, noncatalog bits and all other save fields preserved; stale/cancel/failure/retry OK");
}
