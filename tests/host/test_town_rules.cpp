// 公共事業の操作の計算（地図の枠・共有の資源の種類・近い建物）。ゲームのメモリには触れない。
#include "game/town_buildings.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::town;

static std::uint32_t Profile(std::uint16_t id) { return id == 0x91 || id == 0x92 ? 0x80 : id == 0x95 ? 0x8D : 0x10; }

int main() {
    using namespace rules;
    assert(IsBuilding(0) && IsBuilding(0xFB) && !IsBuilding(EmptyId));
    assert(IsDesignStand(0xDC) && IsDesignStand(0xDD) && !IsDesignStand(0xDB));
    for (std::uint16_t id : {80, 81, 82, 83, 89, 90, 93}) assert(IsSpecial(id));
    assert(!IsSpecial(84) && !IsSpecial(91));
    // 地図の枠の表（ゲームの割り当て関数の結果）。
    assert(MapPool(0) == 'F' && MapPool(4) == '-' && MapPool(76) == 'A' && MapPool(90) == 'B' && MapPool(EmptyId) == '-');
    Slot slots[Slots];
    for (auto &s : slots) s = {EmptyId, 0, 0};
    slots[0] = {76, 20, 20};  // A
    slots[1] = {76, 10, 20};  // A だが x < 16 なので数えない
    slots[2] = {144, 30, 30}; // B
    slots[3] = {0, 40, 40};   // F
    unsigned a = 0, b = 0;
    CountMapPools(slots, a, b);
    assert(a == 1 && b == 1);
    // A は 18 まで、B は工事中の 1 つを足して 8 まで（それを越えるとゲームでも落ちる）。
    assert(!MapWouldCrash(18, 7) && MapWouldCrash(19, 0) && MapWouldCrash(0, 8));
    // 共有の資源の種類: 同じ種類は 1 つ、共有を使わない物は数えない、extra も足す。
    slots[4] = {0x91, 50, 50};
    slots[5] = {0x91, 52, 50};
    slots[6] = {0x92, 54, 50};
    assert(SharedKinds(slots, EmptyId, Profile) == 2);
    assert(SharedKinds(slots, 0x95, Profile) == 3);
    assert(SharedKinds(slots, 0x91, Profile) == 2);
    assert(MaxSharedKinds == 30);
    // 近い建物（空きは数えない）。
    assert(NearestTo(slots, 41, 41) == 3);
    assert(NearestTo(slots, 53, 51) == 5 || NearestTo(slots, 53, 51) == 6);
    assert(HasFreeSlot(slots));
    for (auto &s : slots) s = {1, 0, 0};
    assert(!HasFreeSlot(slots));
    Slot none[Slots];
    for (auto &s : none) s = {EmptyId, 0, 0};
    assert(NearestTo(none, 0, 0) == -1);
    std::puts("test_town_rules: ok");
    return 0;
}
