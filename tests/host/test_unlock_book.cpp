#include "game/unlock_book.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace gohan::game;
using namespace gohan::game::unlock_book;
constexpr Identity owner{1, 2, 3, 4, 5, 6, 7, 0};

bool Bit(const Record &r, unsigned id) {
    return (r.bits[Word(id)] & Mask(id)) != 0;
}
bool Affected(Kind kind, unsigned id) {
    for (unsigned c = 0; c < std::size(Categories); ++c) {
        const auto range = Categories[c];
        if (Selected(kind, c) && id >= range.first && id < range.first + range.count) return true;
    }
    return false;
}
void Check(Kind kind, bool fill, const Record &old, const Record &next, const Sizes &defaults) {
    for (unsigned id = 0x2000 + FirstWord * 32; id < 0x2000 + (FirstWord + WordCount) * 32; ++id)
        assert(Bit(next, id) == (Affected(kind, id) ? fill : Bit(old, id)));
    for (unsigned c = 0; c < std::size(Categories); ++c) {
        const auto range = Categories[c];
        for (unsigned i = 0; i < range.count; ++i) {
            const auto index = range.size_first + i;
            const auto expect = Selected(kind, c) ? (fill ? (old.sizes[index] ? old.sizes[index] : defaults[index]) : 0)
                                                 : old.sizes[index];
            assert(next.sizes[index] == expect);
        }
    }
}
}
int main() {
    Sizes defaults{};
    for (unsigned i = 0; i < defaults.size(); ++i) defaults[i] = 50 + i;
    for (unsigned kind_index = 0; kind_index < 4; ++kind_index) {
        const auto kind = Kind(kind_index);
        for (unsigned seed = 0; seed < 4096; ++seed) {
            Record before;
            for (unsigned i = 0; i < WordCount; ++i)
                before.bits[i] = seed * 0x9E3779B9u + i * 0x31415927u;
            for (unsigned i = 0; i < SizeCount; ++i)
                before.sizes[i] = (seed + i) % 4 ? (seed * 29u + i * 17u) & MaxSize : 0;
            for (bool fill : {false, true}) {
                Record next = before;
                assert(Change(owner, owner, next, defaults, kind, fill) == Result::Ok);
                Check(kind, fill, before, next, defaults);
                const auto once = next;
                assert(Change(owner, owner, next, defaults, kind, fill) == Result::Ok);
                assert(next == once);
            }
        }
    }
    Record record;
    record.sizes[0] = MaxSize;
    record.sizes[71] = 19;
    record.sizes[72] = 123;
    const auto old = record;
    auto swapped = owner;
    swapped.player_id++;
    assert(Change(owner, swapped, record, defaults, Kind::All, true) == Result::NotReady);
    swapped = owner;
    swapped.save++;
    assert(Change(owner, swapped, record, defaults, Kind::All, false) == Result::NotReady);
    swapped = owner;
    swapped.scene++;
    assert(Change(owner, swapped, record, defaults, Kind::All, false) == Result::NotReady);
    assert(Change({}, {}, record, defaults, Kind::All, false) == Result::NotReady);
    assert(Change(owner, owner, record, defaults, Kind(99), true) == Result::Unsupported);
    auto bad_defaults = defaults;
    bad_defaults.back() = 0;
    assert(Change(owner, owner, record, bad_defaults, Kind::All, true) == Result::Failed);
    bad_defaults.back() = MaxSize + 1;
    assert(Change(owner, owner, record, bad_defaults, Kind::All, true) == Result::Failed);
    assert(record == old);
    record.sizes.back() = 0xFFFF;
    const auto corrupt = record;
    assert(Change(owner, owner, record, defaults, Kind::All, true) == Result::Failed);
    assert(record == corrupt);
    // 異常値が別カテゴリなら変更しない。明示消去のみ対象の異常値を0にできる。
    assert(Change(owner, owner, record, defaults, Kind::Insects, true) == Result::Ok);
    Check(Kind::Insects, true, corrupt, record, defaults);
    assert(Change(owner, owner, record, defaults, Kind::All, false) == Result::Ok);
    for (auto size : record.sizes) assert(size == 0);
    assert(Change(owner, owner, record, defaults, Kind::All, true) == Result::Ok);
    assert(record.sizes == defaults);
    // 読戻し時の別変更を維持し、書いた欄のうち自分の値のままのものだけ戻す。
    const Record empty{};
    Record written = empty;
    assert(Change(owner, owner, written, defaults, Kind::Insects, true) == Result::Ok);
    assert(Rollback(empty, written, written) == empty);
    auto changed = written;
    changed.bits[0] ^= 1u; // 虫のID範囲より前
    changed.sizes[0] = 99;
    changed.sizes[72] = 123;
    const auto rolled = Rollback(empty, written, changed);
    assert(rolled.bits[0] == 1u && rolled.sizes[0] == 99 && rolled.sizes[72] == 123);
    for (unsigned i = 1; i < 72; ++i) assert(rolled.sizes[i] == 0);
    std::puts("encyclopedia: 72 insects / 72 fish / 30 seafood, masks and max sizes, 32768 operations, identity and refusal: OK");
}
