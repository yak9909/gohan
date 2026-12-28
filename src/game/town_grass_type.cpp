#include "game/town_grass_type.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <3ds.h>

namespace gohan::game::town_grass_type {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// 村の保存領域の先頭。屋外を読み込む純正処理は形状と崖を各1バイトで読み込む。
constexpr Address ShapeOffset = 0x53481;
constexpr Address GardenGetter = 0x002FB354, ShapeGetter = 0x0075D320;
// 保存処理のスレッド、ファイル入出力の範囲。どれか作動中なら変更しない。
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr CodeCheck Checks[] = {
    {GardenGetter, 12, 0x0ECF4AFE}, {ShapeGetter, 8, 0x90CD75B5}, {vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD},
};
static_assert(ShapeOffset < sizeof(AcnlGardenSavePrefix));
bool ready = false;
Snapshot snapshot;

template<class T> bool Load(Address address, T &out) {
    if (!memory::Readable(address, sizeof(T))) return false;
    out = *reinterpret_cast<const T *>(address);
    return true;
}
bool IdleSave() {
    std::uint32_t thread = 0, offset = 0, size = 0;
    return Load(SaveThread, thread) && Load(SaveIoOffset, offset) && Load(SaveIoSize, size) && !thread && !offset && !size;
}
bool Offline() {
    Address manager = 0;
    // 通信の旗を読む純正関数と clock::Offline の読む範囲を先に確認する。
    return Load(g_NetGameMgrPtr_addr, manager) && memory::IsHeapPointer(manager) &&
           memory::Readable(manager + 0x13268, 0x132AD - 0x13268 + 1) && clock::Offline();
}
bool Writable(Address address) {
    MemInfo area; PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE &&
           (area.perm & MEMPERM_READ) && (area.perm & MEMPERM_WRITE) &&
           address >= area.base_addr && address - area.base_addr < area.size;
}
bool Stable(const switch_watch::Sample &s) {
    return s[switch_watch::Room] == 0 && s[switch_watch::NextRoom] == 0xA5 &&
           s[switch_watch::Requested] == 0xFFFF && !s[switch_watch::Making] && s[switch_watch::Scene] && s[switch_watch::Actor];
}
View Current() {
    if (!ready || !IdleSave() || !Offline()) return {};
    switch_watch::Sample now;
    if (!switch_watch::Read(now) || !Stable(now)) return {};
    const auto actor = reinterpret_cast<Address>(player::LocalActor());
    if (!actor) return {};
    Address garden = 0;
    if (!Load(g_GardenSaveBasePtr_addr, garden) || !memory::IsHeapPointer(garden) ||
        reinterpret_cast<Address>(reinterpret_cast<const void *(*)()>(GardenGetter)()) != garden) return {};
    const auto slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if (slot >= 4) return {};
    const Address owner = garden + offsetof(AcnlGardenSavePrefix, players) + slot * sizeof(AcnlPlayerSave);
    if (reinterpret_cast<Address>(player::LocalSave()) != owner) return {};
    const Address field = garden + ShapeOffset;
    std::uint8_t old = 0;
    if (!Writable(field) || !Load(field, old) || !Valid(old)) return {};
    if (reinterpret_cast<unsigned (*)(const void *)>(ShapeGetter)(reinterpret_cast<const void *>(field - 1)) != old) return {};
    Address again = 0;
    switch_watch::Sample after;
    if (!Load(g_GardenSaveBasePtr_addr, again) || again != garden || !IdleSave() || !Offline() ||
        !switch_watch::Read(after) || !Stable(after) || now[switch_watch::Scene] != after[switch_watch::Scene] || now[switch_watch::Actor] != after[switch_watch::Actor] ||
        reinterpret_cast<Address>(player::LocalActor()) != actor || reinterpret_cast<Address>(player::LocalSave()) != owner) return {};
    return {reinterpret_cast<std::uint8_t *>(field), owner, now[switch_watch::Scene], actor, true};
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
void Shutdown() { ready = false; snapshot = {}; }
bool Read(std::int32_t *choice) {
    if (!choice) return false;
    int value = 0;
    if (!ReadChoice(Current(), snapshot, value)) return false;
    *choice = value;
    return true;
}
Result Write(std::int32_t choice) {
    if (!ready || !Valid(choice)) return Result::Unsupported;
    // 適用時にだけ書く。濃度や周囲のデータ、セーブの開始、描画資源の更新には触らない。
    const auto view = Current();
    return ApplyVerified(view, snapshot, choice, [](const std::uint8_t *field, std::uint8_t &value) {
        return Load(reinterpret_cast<Address>(field), value);
    });
}
} // namespace gohan::game::town_grass_type
