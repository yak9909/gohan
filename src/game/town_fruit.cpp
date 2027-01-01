#include "game/town_fruit.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/own_garden.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <3ds.h>

namespace gohan::game::town_fruit {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// 村のセーブの先頭からの位置。果物は 4 B のアイテム（ID と flags 各 2 B）。
constexpr Address FruitOffset = 0x6223A;
constexpr Address CategoryTable = 0x00871A24;
constexpr unsigned FruitCategory = 0x33, CategoryStride = 12;
// セーブ処理のスレッド、ファイル読み書き中の範囲。どの処理でも動作中は触らない。
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr unsigned NetFlag = 0x132AD;
constexpr CodeCheck Checks[] = {{vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD}};
bool ready = false;
Snapshot snapshot;
static_assert(sizeof(Field) == sizeof(ItemID));
static_assert(FruitOffset + sizeof(Field) <= sizeof(AcnlGardenSavePrefix));

template<class T> bool Load(Address address, T &out) {
    if (!memory::Readable(address, sizeof(T))) return false;
    out = *reinterpret_cast<const T *>(address);
    return true;
}
bool IdleSave() {
    std::uint32_t thread = 0, offset = 0, size = 0;
    return Load(SaveThread, thread) && Load(SaveIoOffset, offset) && Load(SaveIoSize, size) && !thread && !offset && !size;
}
// ゲームの果物カテゴリの先頭・件数と一致する時だけ、通常の5種を出す。
bool FruitRange() {
    constexpr auto entry = CategoryTable + FruitCategory * CategoryStride;
    std::uint16_t first = 0, last = 0;
    std::uint32_t count = 0;
    return Load(entry, first) && Load(entry + 2, last) && Load(entry + 4, count) &&
           first == First && last >= First + Count - 1 && count >= Count;
}
bool Writable(Address address) {
    MemInfo area; PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE &&
           (area.perm & MEMPERM_READ) && (area.perm & MEMPERM_WRITE) &&
           address >= area.base_addr && address - area.base_addr <= area.size &&
           sizeof(Field) <= area.size - (address - area.base_addr);
}
View Current() {
    if (!ready || !IdleSave() || !FruitRange()) return {};
    switch_watch::Sample s;
    if (!switch_watch::Read(s) || s[switch_watch::Room] != 0 || s[switch_watch::NextRoom] != 0xA5 ||
        s[switch_watch::Requested] != 0xFFFF || !s[switch_watch::Scene] || !s[switch_watch::Actor]) return {};
    // 通信中・訪問先・夢見などの住人キャッシュは変更しない。
    Address manager = 0;
    if (!Load(g_NetGameMgrPtr_addr, manager) || !memory::IsHeapPointer(manager) ||
        !memory::Readable(manager + 0x13268, NetFlag - 0x13268 + 1) || !clock::Offline() || !player::LocalActor()) return {};
    const auto slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if (slot >= 4) return {};
    Address garden = 0;
    if (!Load(g_GardenSaveBasePtr_addr, garden) || !memory::IsHeapPointer(garden)) return {};
    const auto resident = garden + offsetof(AcnlGardenSavePrefix, players) + slot * sizeof(AcnlPlayerSave);
    if (reinterpret_cast<Address>(player::LocalSave()) != resident) return {};
    const auto field = garden + FruitOffset;
    if (!Writable(field) || !IdleSave()) return {};
    // 確認したセーブが入れ替わっていないか、最後にもう一度調べる。
    Address again = 0;
    if (!Load(g_GardenSaveBasePtr_addr, again) || again != garden) return {};
    return {reinterpret_cast<Field *>(field), true};
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
void Shutdown() { ready = false; snapshot = {}; }
bool Read(std::int32_t *choice) {
    if (!choice) return false;
    int value = 0;
    if (ReadChoice(Current(), snapshot, value)) {
        *choice = value;
        return true;
    }
    // 変更できない場所でも今の値は見せる。snapshot は空のままなので、Write は NotReady で断る。
    const auto garden = ready && FruitRange() ? OwnGardenForRead() : 0;
    Field field{};
    if (!garden || !Load(garden + FruitOffset, field) || field.flags || !ValidId(field.id)) return false;
    *choice = field.id - First;
    return true;
}
Result Write(std::int32_t choice) {
    if (!ready || !ValidChoice(choice)) return Result::Unsupported;
    // メニューからの適用時に条件を再確認し、ゲームのセーブ処理を起動するのは避ける。
    const auto view = Current();
    const auto result = ApplyChoice(view, snapshot, choice);
    if (result != Result::Ok) return result;
    std::uint16_t value = 0;
    if (!Load(reinterpret_cast<Address>(view.field), value) || value != snapshot.id) {
        snapshot = {};
        return Result::Failed;
    }
    return Result::Ok;
}
} // namespace gohan::game::town_fruit
