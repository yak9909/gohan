#include "game/feet_item.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include <bit>
#include <cstring>

namespace gohan::game::feet_item {
namespace {
using namespace generated;
int Room() { return reinterpret_cast<Room_GetCurrentId_t>(Room_GetCurrentId_addr)(); }
std::uintptr_t Map() { return std::uintptr_t(reinterpret_cast<Field_GetMapManager_t>(Field_GetMapManager_addr)()); }
}
bool Read(std::uint32_t &value) {
    const int room = Room();
    // 部屋のない時やタイトル、プレイヤー選択の場面では読まない。
    if (room < 0 || room >= 0xA5 || room == 0x5E || room == 0x63) return false;
    const auto actor = reinterpret_cast<std::uintptr_t>(player::LocalActor());
    unsigned x, z;
    if (!actor || !memory::Readable(actor, 0x484) || !player::WorldGrid(x, z)) return false;
    const auto map = Map();
    if (!memory::IsHeapPointer(map) || !memory::Readable(map, 0x24)) return false;
    // ゲーム自身が現在の部屋の表を選び、エーカーと床の層の存在を確かめる。
    const auto *item = reinterpret_cast<const std::uint32_t *(*)(std::uintptr_t, int, int, unsigned)>(
        Field_GetItemAtXY_addr)(map, std::bit_cast<std::int32_t>(std::uint32_t(x)), std::bit_cast<std::int32_t>(std::uint32_t(z)), 0);
    const auto address = reinterpret_cast<std::uintptr_t>(item);
    if (!memory::IsHeapPointer(address) || !memory::Readable(address, sizeof(*item)) ||
        Room() != room || Map() != map) return false;
    std::memcpy(&value, item, sizeof(value));
    return true;
}
} // namespace gohan::game::feet_item
