#include "game/cheats.hpp"
#include "game/generated/api.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>

using namespace gohan::game;
namespace {
constexpr auto kFrameHandledBranch = 0x00659160u;
constexpr auto kFrameHandled = 0x006591B8u;
constexpr auto kFrameUnhandled = 0x006591C0u;
constexpr auto kOrdinaryActions = 0x00677544u;
constexpr auto kHoleHandled = 0x00677598u;
constexpr auto kFrameTrap = generated::PatchTrap0_addr;
constexpr auto kFootTrap = generated::PatchTrap1_addr;
constexpr auto kOrigFrameHandled = 0x1A000014u;
constexpr auto kOrigFrameTrap = 0x0A00000Fu;
constexpr auto kOrigFootTrap = 0x1A00002Du;
std::map<std::uintptr_t, std::uint32_t> words;
std::vector<std::uintptr_t> writes;
std::uintptr_t fail = 0;
bool supported = true;
bool Read(std::uintptr_t addr, std::uint32_t &word) {
    auto it = words.find(addr);
    if (it == words.end()) return false;
    word = it->second;
    return true;
}
bool Write(std::uintptr_t addr, std::uint32_t word) {
    if (addr == fail) return false;
    words.at(addr) = word;
    writes.push_back(addr);
    return true;
}
void Sync(std::uintptr_t addr, std::size_t n) { assert(n == 4 && writes.back() == addr); }
constexpr PatchMemory memory{Read, Write, Sync};
void Reset() {
    words = {{kFrameHandledBranch, kOrigFrameHandled}, {kFrameTrap, kOrigFrameTrap}, {kFootTrap, kOrigFootTrap}};
    writes.clear();
    fail = 0;
    supported = true;
}
// ARM の条件付き B を追う。条件を満たさない場合は次の命令へ進む。
std::uintptr_t Next(std::uintptr_t pc, bool zero) {
    const auto word = words.at(pc);
    assert((word & 0x0F000000u) == 0x0A000000u);
    const auto cond = word >> 28;
    assert(cond == 0 || cond == 1 || cond == 14);
    if ((cond == 0 && !zero) || (cond == 1 && zero)) return pc + 4;
    auto displacement = static_cast<std::int32_t>((word & 0xFFFFFFu) << 8) >> 6;
    return static_cast<std::uintptr_t>(static_cast<std::int64_t>(pc) + 8 + displacement);
}
enum class Route { Handled, Unhandled, Fall, OrdinaryActions };
Route Frame(bool earlierHandled, bool wantsTrapCheck) {
    auto target = Next(kFrameHandledBranch, !earlierHandled);
    if (target == kFrameHandled) return Route::Handled;
    assert(target == kFrameHandledBranch + 4);
    // 入力条件を調べ、真なら純正は埋設物の判定に進む。
    target = Next(kFrameTrap, !wantsTrapCheck);
    if (target == kFrameUnhandled) return Route::Unhandled;
    assert(target == kFrameTrap + 4);
    return Route::Fall;
}
Route Foot(bool overHole, bool probeOnly) {
    // 足元の穴判定に入らない条件は最初から純正の通常アクション経路。
    if (!overHole) return Route::OrdinaryActions;
    auto target = Next(kFootTrap, !probeOnly);
    if (target == kOrdinaryActions) return Route::OrdinaryActions;
    if (target == kHoleHandled) return Route::Handled;
    assert(target == kFootTrap + 4);
    return Route::Fall;
}
void CheckRoutes(bool on) {
    for (bool earlier : {false, true}) for (bool wants : {false, true}) {
        auto expected = earlier ? Route::Handled : (!wants || on) ? Route::Unhandled : Route::Fall;
        assert(Frame(earlier, wants) == expected);
    }
    for (bool hole : {false, true}) for (bool probe : {false, true}) {
        auto expected = !hole || on ? Route::OrdinaryActions : probe ? Route::Handled : Route::Fall;
        assert(Foot(hole, probe) == expected);
    }
}
}
namespace gohan::game {
const PatchMemory &NativePatchMemory() { return memory; }
bool IsSupportedTitle() { return supported; }
}
int main() {
    using namespace cheats;
    constexpr auto trap = Patch::Trap;
    assert(WordCrc32(kOrigFrameTrap) == generated::PatchTrap0_crc32);
    assert(WordCrc32(kOrigFootTrap) == generated::PatchTrap1_crc32);
    Reset();
    supported = false;
    assert(Wire(trap) == Result::Unsupported && Set(trap, true) == Result::Unsupported);
    assert(writes.empty() && !IsApplied(trap));
    supported = true;
    assert(Wire(trap) == Result::Ok && !IsApplied(trap));
    assert(writes.empty());
    CheckRoutes(false);
    for (unsigned repeat = 0; repeat < 2; ++repeat) {
        writes.clear();
        assert(Set(trap, true) == Result::Ok && IsApplied(trap));
        assert((writes == std::vector<std::uintptr_t>{kFrameTrap, kFootTrap}));
        assert(words.at(kFrameHandledBranch) == kOrigFrameHandled);
        CheckRoutes(true);
        writes.clear();
        assert(Set(trap, false) == Result::Ok && !IsApplied(trap));
        assert((writes == std::vector<std::uintptr_t>{kFootTrap, kFrameTrap}));
        assert(words.at(kFrameTrap) == kOrigFrameTrap && words.at(kFootTrap) == kOrigFootTrap);
        CheckRoutes(false);
    }
    assert(Set(trap, true) == Result::Ok);
    Shutdown(trap);
    CheckRoutes(false);
    assert(!IsApplied(trap));
    // 2語を先に照合する。不一致や非対応時には書き換えない。
    Reset();
    words[kFootTrap] ^= 1;
    assert(Wire(trap) == Result::Unsupported && writes.empty());
    Reset();
    assert(Wire(trap) == Result::Ok);
    fail = kFootTrap;
    assert(Set(trap, true) == Result::Failed && !IsApplied(trap));
    assert(words.at(kFrameTrap) == kOrigFrameTrap && words.at(kFrameHandledBranch) == kOrigFrameHandled);
    fail = 0;
    Shutdown(trap);
    CheckRoutes(false);
    std::puts("穴落下パッチの分岐とオン・オフ・失敗復元: 成功");
}
