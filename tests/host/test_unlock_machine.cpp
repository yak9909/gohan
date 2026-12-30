#include "game/unlock_machine.hpp"
inline constexpr unsigned N = 3;

#include <array>
#include <cassert>
#include <cstdio>
namespace {
using namespace gohan::game;
using namespace gohan::game::save_unlock;
constexpr Owner Me{0x100000, 0x1000A0, 0x200000, 0x300000, 0x400000, 0, 11, 22};
struct Fake {
    std::array<ByteEdit, N> edits;
    std::array<std::uint8_t, N> bytes{};
    int blocked = -1, failWrite = -1;
    unsigned writes = 0;
    mutable unsigned reads = 0;
    unsigned failRead = 0;
    int Index(Address address) const {
        for (unsigned i = 0; i < N; ++i) if (edits[i].address == address) return int(i);
        return -1;
    }
    bool Writable(Address address) const { const int i = Index(address); return i >= 0 && i != blocked; }
    bool Read(Address address, std::uint8_t &out) const {
        const int i = Index(address); if (++reads == failRead || i < 0) return false;
        out = bytes[i]; return true;
    }
    bool Write(Address address, std::uint8_t v) {
        const int i = Index(address); if (!Writable(address) || i == failWrite) return false;
        bytes[i] = v; ++writes; return true;
    }
};
void ContextGuards() {
    namespace watch = gohan::game::switch_watch;
    watch::Sample sample{};
    sample[watch::Room] = 0;
    sample[watch::NextRoom] = 0xA5;
    sample[watch::Requested] = 0xFFFF;
    sample[watch::Scene] = 0x3308638C;
    sample[watch::Actor] = 0x33099E3C;
    sample[watch::Making] = 1;
    // 実機報告の通常稼働状態: 遷移受理済み、ローカル通信管理、他人なし。
    assert(Area(sample, 0, 0) == Refusal::None);
    sample[watch::Making] = 0;
    assert(Area(sample, 0, 0) == Refusal::None);
    assert(Area(sample, 1, 0) == Refusal::Moving && Area(sample, 0, 1) == Refusal::Moving);
    for (const unsigned i : {watch::Scene, watch::Actor, watch::NextRoom, watch::Requested}) {
        auto changed = sample; changed[i] = 0;
        assert(Area(changed, 0, 0) == Refusal::Moving);
    }
    for (unsigned i = watch::FirstBackup; i < watch::FirstBackup + 3; ++i) {
        auto changed = sample; changed[i] = 1;
        assert(Area(changed, 0, 0) == Refusal::Moving);
    }
    sample[watch::Room] = 1;
    assert(Area(sample, 0, 0) == Refusal::NotInTown);
    assert(NetOffline(6, 4, 0, 0, 0));
    assert(NetOffline(6, 0, 1, 0, 1));
    for (unsigned mode = 0; mode < 8; ++mode) assert(NetOffline(mode, 4, 0, 0, 0) == (mode == 6));
    assert(!NetOffline(6, 4, 1, 0, 1));
    assert(!NetOffline(6, 0, 3, 0, 2));
    assert(!NetOffline(6, 0, 1, 1, 1));
    assert(!NetOffline(6, 0, 1, 0, 2));
    assert(Activity(Phase::Capture, false, true, false) == Refusal::None);
    assert(Activity(Phase::Commit, false, true, false) == Refusal::Menu);
    for (auto phase : {Phase::Capture, Phase::Commit}) {
        assert(Activity(phase, true, true, true) == Refusal::Saving);
        assert(Activity(phase, false, false, true) == Refusal::Online);
        assert(Activity(phase, false, true, true) == Refusal::None);
    }
}
void Guards(Fake &memory) {
    const auto start = memory.bytes;
    auto same = [] { return Me; };
    auto other = Me;
    other.playerId = 33;
    assert(Apply(Me, memory.edits, memory, [&] { return other; }) == Result::NotReady);
    other = Me; other.scene++;
    assert(Apply(Me, memory.edits, memory, [&] { return other; }) == Result::NotReady);
    other = Me; other.save += 0xA480; other.slot++;
    assert(Apply(Me, memory.edits, memory, [&] { return other; }) == Result::NotReady);
    assert(Apply(Owner{}, memory.edits, memory, same) == Result::NotReady);
    unsigned calls = 0;
    assert(Apply(Me, memory.edits, memory, [&] { return calls++ == 0 ? Me : other; }) == Result::NotReady);
    assert(memory.bytes == start && memory.writes == 0);
    memory.blocked = N - 1;
    assert(Apply(Me, memory.edits, memory, same) == Result::NotReady);
    memory.blocked = -1;
    assert(memory.bytes == start && memory.writes == 0);
    memory.failWrite = N - 1;
    assert(Apply(Me, memory.edits, memory, same) == Result::Failed);
    memory.failWrite = -1;
    assert(memory.bytes == start);
    memory.reads = 0;
    memory.failRead = N + 1; // 最初の読戻しだけ失敗。元値を確認して戻す。
    assert(Apply(Me, memory.edits, memory, same) == Result::Failed);
    assert(memory.bytes == start);
    memory.failRead = 0;
    memory.reads = 0;
    calls = 0;
    assert(Apply(Me, memory.edits, memory, [&] { return calls++ < 2 ? Me : other; }) == Result::Failed);
    assert(memory.reads == N); // 交代後には古い領域を読まない。
    memory.bytes = start;
}
}

int main() {
    using namespace gohan::game::unlock_machine;
    Fake memory{Edits(Me)};
    assert(memory.edits[0].address == Me.save + 0x5710);
    assert(memory.edits[1].address == Me.save + 0x5711);
    assert(memory.edits[2].address == Me.garden + 0x621D5);
    ContextGuards();
    Guards(memory);
    auto same = [] { return Me; };
    // 0..15の途中段階、隣接フラグの全組合せ、三番目の欄も全値。
    for (unsigned a = 0; a < 256; ++a)
        for (unsigned b = 0; b < 256; ++b)
            for (unsigned c = 0; c < 256; c += 17) {
                memory.bytes = {static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b), static_cast<std::uint8_t>(c)};
                memory.writes = 0;
                assert(Apply(Me, memory.edits, memory, same) == Result::Ok);
                assert(memory.bytes[0] == ((a & ~0x78u) | 0x50u));
                assert(memory.bytes[1] == (b | 1u) && memory.bytes[2] == (c | 128u));
                const auto writes = memory.writes;
                assert(Apply(Me, memory.edits, memory, same) == Result::Ok && memory.writes == writes);
            }
    std::puts("machine: count 10 and exact mask, owner, cancelled, read-only, rollback, idempotence passed");
}
