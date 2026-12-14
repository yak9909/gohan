#include "game/field_items.hpp"
#include "game/building_shapes.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/town_buildings.hpp"
#include <cstring>

namespace gohan::game::field_items {
namespace {
using namespace generated;
constexpr int TilesX = 112, TilesY = 96;
template<class F> F *Fn(std::uintptr_t address) { return reinterpret_cast<F *>(address); }
// 村の表（アイテムのマス・エーカーの範囲を持つ。ゲームの Field_GetMapManager が返す物）。
std::uint32_t Field() {
    const std::uint32_t field = reinterpret_cast<const std::uint32_t *>(g_RoomDataTable_addr)[0];
    return field >= 0x08000000u && field < 0x40000000u && !(field & 3u) ? field : 0;
}
std::uint32_t *ItemAt(int x, int y) {
    const auto field = Field();
    if (!field || x < 0 || y < 0 || x >= TilesX || y >= TilesY) return nullptr;
    return Fn<std::uint32_t *(std::uint32_t, int, int, unsigned)>(Field_GetItemAtXY_addr)(field, x, y, 0);
}
bool Empty(std::uint32_t value) { return (value & 0x7FFFu) == 0x7FFEu; }
}

bool Read(int x, int y, std::uint32_t &value) {
    const auto *item = ItemAt(x, y);
    if (!item) return false;
    value = *item;
    return true;
}
bool Put(int x, int y, std::uint32_t value) {
    if (!ItemAt(x, y)) return false;
    if (!Fn<int(std::uint32_t, const std::uint32_t *, int, int, unsigned)>(Field_SetItemAtWorldXY_addr)(Field(), &value, x, y, 0))
        return false;
    // 村の物体の表があれば、そのマスの物体を作り直させる。
    if (*reinterpret_cast<const std::uint32_t *>(g_FgobjProc_addr))
        Fn<void(unsigned, unsigned, unsigned)>(Field_MarkDirty_addr)(unsigned(x), unsigned(y), 1);
    return true;
}
bool Place(int x, int y, std::uint16_t id) {
    const auto *item = ItemAt(x, y);
    if (!item || !Empty(*item)) return false;
    return Put(x, y, id); // 上位（旗）は 0
}
bool Erase(int x, int y) {
    const auto *item = ItemAt(x, y);
    if (!item || Empty(*item)) return false;
    Fn<void(int, int, std::uint32_t)>(Field_DeleteItemAt_addr)(x, y, Field());
    return true;
}
unsigned Category(std::uint32_t value) {
    std::uint32_t copy = value;
    return reinterpret_cast<Item_GetCategory_t>(Item_GetCategory_addr)(reinterpret_cast<std::uint16_t *>(&copy));
}
bool IsFlower(unsigned category) {
    return reinterpret_cast<Item_IsFlowerCategory_t>(Item_IsFlowerCategory_addr)(int(category));
}
bool Acres(int &x0, int &y0, int &x1, int &y1) {
    const auto field = Field();
    if (!field || !memory::Readable(field, 16)) return false;
    std::int32_t v[4];
    std::memcpy(v, reinterpret_cast<const void *>(field), sizeof(v));
    x0 = v[0]; y0 = v[1]; x1 = v[2]; y1 = v[3];
    return true;
}
unsigned BuildingCells(Cell *out, unsigned capacity) {
    town::Slot slots[town::Slots];
    if (!town::ReadSlots(slots)) return 0;
    unsigned n = 0;
    for (const auto &s : slots) {
        if (!town::rules::IsBuilding(s.id)) continue;
        const auto &shape = shapes::ShapeOf(s.id);
        for (unsigned k = 0; k < shape.count && n < capacity; ++k) {
            const int x = int(s.x) + shape.dx[k], y = int(s.y) + shape.dy[k];
            if (x >= 0 && y >= 0 && x < TilesX && y < TilesY) out[n++] = {std::uint8_t(x), std::uint8_t(y)};
        }
    }
    return n;
}
} // namespace gohan::game::field_items
