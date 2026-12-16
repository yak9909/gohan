#pragma once
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/room_layout.hpp"
#include <cstddef>

// 部屋の家具の実体とマップの品。ゲームのスレッドから。
namespace gohan::game::furniture_actor {
using Actor = generated::AcnlFurnitureLifecyclePrefix_F016;
static_assert(offsetof(Actor, destroyRequested) == 15 && offsetof(Actor, createFlags) == 102 && offsetof(Actor, state) == 1528 &&
              offsetof(Actor, currentLayer) == 1972);
static_assert(sizeof(room_layout::Item) == sizeof(generated::ItemID));
inline constexpr std::uint8_t CreateDone = 2;
inline const generated::ItemID *Native(const room_layout::Item &item) { return reinterpret_cast<const generated::ItemID *>(&item); }
// 生成も置く動きも済み、状態を替えられる。
inline bool Ready(Actor *actor) {
    const auto address = reinterpret_cast<std::uintptr_t>(actor);
    if (!memory::IsHeapPointer(address) || !memory::Readable(address, sizeof(Actor)) || actor->destroyRequested ||
        !(actor->createFlags & CreateDone) || actor->state != generated::FtrStateReady_F016)
        return false;
    constexpr unsigned ReadySlot = 144 / 4;
    const auto *vt = static_cast<const std::uintptr_t *>(actor->vtable);
    return memory::Readable(reinterpret_cast<std::uintptr_t>(vt + ReadySlot), 4) && reinterpret_cast<int (*)(Actor *)>(vt[ReadySlot])(actor);
}
// 今の部屋のマス（0〜15）にある家具。家具でなければ nullptr。
inline const room_layout::Item *At(int x, int z, unsigned layer) {
    using namespace generated;
    constexpr int size = room_layout::MapSize;
    const auto field = reinterpret_cast<Field_GetMapManager_t>(Field_GetMapManager_addr)();
    if (!field || x < 0 || z < 0 || x >= size || z >= size || layer >= room_layout::Layers) return nullptr;
    const auto *item = reinterpret_cast<const room_layout::Item *(*)(std::uint32_t, int, int, unsigned)>(Field_GetItemAtXY_addr)(
        std::uint32_t(field), x, z, layer);
    if (!item) return nullptr;
    const auto *param = reinterpret_cast<ItemParam_GetRecord_t>(ItemParam_GetRecord_addr)(Native(*item));
    return param && reinterpret_cast<ItemParam_HasFurnitureActorFamily_t>(ItemParam_HasFurnitureActorFamily_addr)(param) ? item : nullptr;
}
} // namespace gohan::game::furniture_actor
