#include "game/no_player_push.hpp"
#include "game/code_ownership.hpp"
#include "game/hook_batch.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>

using namespace gohan::game;
namespace {
constexpr std::uintptr_t site = 0x00650DE4;
constexpr std::uint32_t original = 0xED9D0A00u, enabled = 0xEA000014u;
constexpr std::uintptr_t wall = 0x0064F03C;
const std::map<std::uintptr_t, std::uint32_t> stock = {
    {site, original},
    {0x00650D80, 0x2A00002Du}, // 状態による元の条件分岐
    {0x00650DDC, 0xE3C22008u}, {0x00650DE0, 0xE5C428C5u}, // 押し出しフラグを落とす
    {0x00650E3C, 0xE28DD010u}, {0x00650E40, 0xE8BD8010u}, // 元の関数の復帰
    {0x00653060, 0xEBFFF741u}, // 本人の状態更新側は変えない
    {0x0068C714, 0xEBFF0931u}, // 地形判定は変更しない
    {wall, 0xE3A07001u}, // 既存の壁判定の原語
};
std::map<std::uintptr_t, std::uint32_t> memory = stock;
std::vector<std::uintptr_t> writes, syncs;
bool supported = true, contextMatches = true, failOnce = false;
bool Read(std::uintptr_t a, std::uint32_t &v) {
    const auto it = memory.find(a);
    if (it == memory.end()) return false;
    v = it->second;
    return true;
}
bool Write(std::uintptr_t a, std::uint32_t v) {
    assert(a == site || a == wall);
    if (failOnce) { failOnce = false; return false; }
    memory.at(a) = v;
    writes.push_back(a);
    return true;
}
void Sync(std::uintptr_t a, std::size_t n) {
    assert(n == 4 && writes.back() == a);
    syncs.push_back(a);
}
const PatchMemory access{Read, Write, Sync};
void Reset() {
    no_player_push::Shutdown();
    memory = stock;
    writes.clear(); syncs.clear();
    supported = true; contextMatches = true; failOnce = false;
}
std::uintptr_t Next() {
    const auto word = memory.at(site);
    if (word == original) return site + 4;
    assert((word >> 24) == 0xEAu);
    auto displacement = static_cast<std::int32_t>(word & 0xFFFFFFu);
    if (displacement & 0x800000) displacement -= 0x1000000;
    return site + 8 + displacement * 4;
}
} // namespace
namespace gohan::game {
const PatchMemory &NativePatchMemory() { return access; }
bool IsSupportedTitle() { return supported; }
bool VerifyNative(std::span<const CodeCheck> checks) {
    // 原本の CRC の再照合は別の試験で行う。ここでは実装が検査を外さないことを確かめる。
    assert(checks.size() == 2);
    assert(checks[0].address == 0x00650D6C && checks[0].length == 0xD8 && checks[0].crc == 0x20A0E52Au);
    assert(checks[1].address == 0x00653044 && checks[1].length == 0x28 && checks[1].crc == 0x2E2D2DF2u);
    return supported && contextMatches;
}
} // namespace gohan::game

int main() {
    namespace push = no_player_push;
    assert(WordCrc32(original) == 0x36873058u);
    assert(push::Set(true) == Result::Unsupported && !push::IsApplied());
    assert(push::Wire() == Result::Ok && push::Wire() == Result::Ok);
    assert(!push::IsApplied() && writes.empty() && memory == stock && Next() == site + 4);
    assert(push::Set(true) == Result::Ok && push::IsApplied());
    assert(memory.at(site) == enabled && Next() == 0x00650E3C);
    for (const auto &[address, value] : stock)
        if (address != site) assert(memory.at(address) == value);
    assert((writes == std::vector<std::uintptr_t>{site}) && writes == syncs);
    assert(push::Set(false) == Result::Ok && !push::IsApplied() && memory == stock && Next() == site + 4);
    assert((writes == std::vector<std::uintptr_t>{site, site}) && writes == syncs);
    assert(push::Set(true) == Result::Ok && push::Set(true) == Result::Ok);
    push::Shutdown();
    assert(!push::IsApplied() && memory == stock && push::Set(true) == Result::Unsupported);

    Reset();
    supported = false;
    assert(push::Wire() == Result::Unsupported && push::Set(true) == Result::Unsupported && writes.empty());
    Reset();
    contextMatches = false;
    assert(push::Wire() == Result::Unsupported && push::Set(true) == Result::Unsupported && writes.empty());
    Reset();
    memory[site] ^= 1;
    assert(push::Wire() == Result::Unsupported && push::Set(true) == Result::Unsupported && writes.empty());
    Reset();
    const int owner = 1;
    assert(code_ownership::Take(&owner, site));
    assert(push::Wire() == Result::Unsupported && writes.empty());
    code_ownership::Release(&owner);
    assert(push::Wire() == Result::Ok);
    failOnce = true;
    assert(push::Set(true) == Result::Failed && !push::IsApplied() && memory == stock);
    assert(push::Set(true) == Result::Ok);
    failOnce = true;
    assert(push::Set(false) == Result::Failed && push::IsApplied());
    push::Shutdown();
    assert(memory == stock && writes == syncs);

    // 別の移動用語の所有・変更・復元とは独立に入切できる。
    Reset();
    const PatchWord movement[] = {{wall, 0xE3A07000u, WordCrc32(stock.at(wall))}};
    PatchSet other(access, movement);
    assert(other.Wire() == Result::Ok && other.Set(true) == Result::Ok);
    assert(push::Wire() == Result::Ok && push::Set(true) == Result::Ok);
    assert(other.IsApplied() && push::IsApplied());
    assert(push::Set(false) == Result::Ok && other.IsApplied());
    assert(push::Set(true) == Result::Ok && other.Set(false) == Result::Ok && push::IsApplied());
    push::Shutdown();
    other.Shutdown();
    assert(memory == stock && writes == syncs);
    assert(push::Wire() == Result::Ok && !push::IsApplied());
    push::Shutdown();
    assert(memory == stock);
    std::puts("no_player_push: guards, branch, restore and movement coexistence OK");
}
