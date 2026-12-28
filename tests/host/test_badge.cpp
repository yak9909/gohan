#include "features/badge/badge.hpp"
#include "game/badge.hpp"
#include "game/code_ownership.hpp"
#include "menu_ids.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>

using namespace gohan::game;
namespace {
constexpr std::uintptr_t spawn = 0x0069BA44, guide = 0x0069A4A4;
constexpr std::uint32_t spawnOriginal = 0x1A00005Eu, guideOriginal = 0x1A000022u;
const std::map<std::uintptr_t, std::uint32_t> original = {
    {spawn, spawnOriginal}, {guide, guideOriginal},
    {0x0069BBC4, 0xE320F000u}, {0x0069A534, 0xE3A00000u},
    {0x0069BBA4, 0xEBFB7C94u}, // 実際の生成呼び出しは変更しない
    {0x0071542C, 0xE92D4070u}, // 獲得条件の集計も変更しない
};
std::map<std::uintptr_t, std::uint32_t> words = original;
std::vector<std::uintptr_t> writes, synced;
std::uintptr_t failOnce = 0;
bool supported = true;
bool Read(std::uintptr_t a, std::uint32_t &v) {
    auto it = words.find(a);
    if (it == words.end()) return false;
    v = it->second;
    return true;
}
bool Write(std::uintptr_t a, std::uint32_t v) {
    if (failOnce == a) { failOnce = 0; return false; }
    assert(a == spawn || a == guide);
    words[a] = v;
    writes.push_back(a);
    return true;
}
void Sync(std::uintptr_t a, std::size_t n) {
    assert(n == 4 && writes.back() == a);
    synced.push_back(a);
}
const PatchMemory mock{Read, Write, Sync};
void Reset() {
    badge::Shutdown();
    words = original;
    writes.clear();
    synced.clear();
    failOnce = 0;
    supported = true;
}
// 条件フラグと分岐命令から、実際に進む番地を計算する。
std::uintptr_t Next(std::uintptr_t address, bool zero) {
    const auto instruction = words.at(address);
    const auto condition = instruction >> 28;
    assert((instruction & 0x0F000000u) == 0x0A000000u);
    assert(condition == 1 || condition == 14);
    auto displacement = static_cast<std::int32_t>(instruction & 0x00FFFFFFu);
    if (displacement & 0x00800000) displacement -= 0x01000000;
    return condition == 14 || !zero ? address + 8 + displacement * 4 : address + 4;
}
} // namespace
namespace gohan::game {
const PatchMemory &NativePatchMemory() { return mock; }
bool IsSupportedTitle() { return supported; }
} // namespace gohan::game
int main() {
    assert(WordCrc32(spawnOriginal) == 0xF7F45EF7u && WordCrc32(guideOriginal) == 0xD61D41D3u);
    assert(badge::Set(true) == Result::Unsupported);
    assert(badge::Wire() == Result::Ok && !badge::IsApplied());
    assert(words == original && writes.empty());
    assert(Next(spawn, true) == spawn + 4 && Next(spawn, false) == 0x0069BBC4);
    assert(Next(guide, true) == guide + 4 && Next(guide, false) == 0x0069A534);
    assert(badge::Set(true) == Result::Ok && badge::IsApplied());
    for (bool zero : {false, true}) {
        assert(Next(spawn, zero) == 0x0069BBC4);
        assert(Next(guide, zero) == 0x0069A534);
    }
    for (const auto &[address, value] : original)
        if (address != spawn && address != guide) assert(words.at(address) == value);
    assert((writes == std::vector<std::uintptr_t>{spawn, guide}) && writes == synced);
    assert(badge::Set(false) == Result::Ok && !badge::IsApplied());
    assert((writes == std::vector<std::uintptr_t>{spawn, guide, guide, spawn}) && writes == synced);
    assert(words == original);
    assert(badge::Set(true) == Result::Ok);
    badge::Shutdown();
    assert(words == original && badge::Set(true) == Result::Unsupported);

    Reset();
    supported = false;
    assert(badge::Wire() == Result::Unsupported && badge::Set(true) == Result::Unsupported);
    assert(writes.empty());
    Reset();
    words[guide] ^= 1;
    assert(badge::Wire() == Result::Unsupported && badge::Set(true) == Result::Unsupported);
    assert(writes.empty());
    Reset();
    const int other = 1;
    assert(code_ownership::Take(&other, guide));
    assert(badge::Wire() == Result::Unsupported && writes.empty());
    code_ownership::Release(&other);
    assert(badge::Wire() == Result::Ok);
    failOnce = guide;
    assert(badge::Set(true) == Result::Failed && !badge::IsApplied());
    assert(words == original && writes == synced);
    badge::Shutdown();
    assert(badge::Wire() == Result::Ok && badge::Set(true) == Result::Ok);
    badge::Shutdown();
    assert(words == original);
    // メニューの実際の状態バインドと終了処理を通しても同じ挙動になる。
    const auto &feature = gohan::features::badge::Feature();
    const auto bindings = gohan::features::badge::Bindings();
    namespace menu = gohan::menu;
    assert(bindings.size() == 1 && bindings[0].item == static_cast<menu::u16>(menu::MenuId::GameBadge));
    assert(bindings[0].behavior == menu::Behavior::State);
    assert(feature.Wire());
    const auto &binding = bindings[0].patch;
    assert(!binding.is_active() && words == original);
    assert(binding.set(true) == menu::Result::Ok && binding.is_active());
    assert(Next(spawn, true) == 0x0069BBC4 && Next(guide, true) == 0x0069A534);
    assert(binding.set(false) == menu::Result::Ok && !binding.is_active() && words == original);
    assert(binding.set(true) == menu::Result::Ok);
    feature.Shutdown();
    assert(!binding.is_active() && words == original);
    std::puts("badge spawn, guide and menu patches: OK");
}


