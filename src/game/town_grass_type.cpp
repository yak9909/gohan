#include "game/town_grass_type.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/own_garden.hpp"
#include "game/unlock_machine_boat_owner.hpp"
#include <3ds.h>

namespace gohan::game::town_grass_type {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// 村の保存領域の先頭。屋外を読み込む純正処理は形状と崖を各1バイトで読み込む。
constexpr Address ShapeOffset = 0x53481;
constexpr Address ShapeGetter = 0x0075D320;
constexpr CodeCheck Checks[] = {
    {ShapeGetter, 8, 0x90CD75B5},
};
static_assert(ShapeOffset < sizeof(AcnlGardenSavePrefix));
bool ready = false;
Snapshot snapshot;

template<class T> bool Load(Address address, T &out) {
    if (!memory::Readable(address, sizeof(T))) return false;
    out = *reinterpret_cast<const T *>(address);
    return true;
}
bool Writable(Address address) {
    MemInfo area; PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE &&
           (area.perm & MEMPERM_READ) && (area.perm & MEMPERM_WRITE) &&
           address >= area.base_addr && address - area.base_addr < area.size;
}
View Current() {
    if (!ready) return {};
    const auto owner = save_unlock::Current();
    if (!owner) return {};
    const auto field = owner.garden + ShapeOffset;
    std::uint8_t old = 0;
    if (!Writable(field) || !Load(field, old) || !Valid(old)) return {};
    if (reinterpret_cast<unsigned (*)(const void *)>(ShapeGetter)(reinterpret_cast<const void *>(field - 1)) != old ||
        save_unlock::Current() != owner) return {};
    return {reinterpret_cast<std::uint8_t *>(field), owner.save, owner.scene, owner.actor, true,
        owner.playerId, owner.townId, owner.net};
}
} // namespace

bool Wire() { return ready = save_unlock::VerifyOwner() && VerifyNative(Checks); }
void Shutdown() { ready = false; snapshot = {}; }
bool Read(std::int32_t *choice) {
    if (!choice) return false;
    int value = 0;
    if (ReadChoice(Current(), snapshot, value)) {
        *choice = value;
        return true;
    }
    // 変更できない場所でも今の値は見せる。snapshot は空のままなので、Write は NotReady で断る。
    const auto garden = ready ? OwnGardenForRead() : 0;
    std::uint8_t shape = 0;
    if (!garden || !Load(garden + ShapeOffset, shape) || !Valid(shape)) return false;
    *choice = shape;
    return true;
}
Result Write(std::int32_t choice) {
    if (!ready || !Valid(choice)) return Result::Unsupported;
    // 適用時にだけ書く。濃度や周囲のデータ、セーブの開始、描画資源の更新には触らない。
    const auto view = Current();
    return ApplyVerified(view, snapshot, choice, [view](const std::uint8_t *field, std::uint8_t &value) {
        const auto now = Current();
        if (!Safe(now) || now.owner != view.owner || now.scene != view.scene || now.actor != view.actor ||
            now.player_id != view.player_id || now.town_id != view.town_id || now.net != view.net || field != now.field)
            return false;
        return Load(reinterpret_cast<Address>(field), value);
    });
}
} // namespace gohan::game::town_grass_type
