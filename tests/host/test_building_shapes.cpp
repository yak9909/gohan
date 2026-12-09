// 建物の衝突判定の形とカーソルの下の建物（計算だけ。ゲームのメモリには触れない）。
#include "game/building_shapes.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace gohan::game;

static std::uint8_t fp[shapes::FootprintBytes];
static void Put(int r, int c, std::uint8_t code) { fp[160 * r + 10 * c + 8] = code; }
static bool Blocks(std::uint8_t code) { return code == 9; } // 試験では 9 だけ「花を植えられない」

static shapes::Shape bench, lamp;
static const shapes::Shape *ShapeOf(std::uint16_t id) { return id == 1 ? &bench : &lamp; }

int main() {
    // 植えられないマス（9）があれば、そのマスだけ。基点（行 7・列 7）からの差で持つ。
    std::memset(fp, 0, sizeof(fp));
    Put(6, 6, 5); Put(6, 7, 5); Put(6, 8, 5); Put(7, 6, 5); Put(7, 7, 9); Put(7, 8, 9); Put(8, 6, 5); Put(8, 7, 5); Put(8, 8, 5);
    shapes::FromFootprint(fp, Blocks, bench);
    assert(bench.count == 2 && bench.Covers(10, 10, 10, 10) && bench.Covers(10, 10, 11, 10) && !bench.Covers(10, 10, 9, 10));
    // 植えられないマスが無ければ、範囲（3 × 3）を一回り削った四角 = 基点の 1 マス。
    std::memset(fp, 0, sizeof(fp));
    for (int r = 6; r <= 8; ++r) for (int c = 6; c <= 8; ++c) Put(r, c, 5);
    shapes::FromFootprint(fp, Blocks, lamp);
    assert(lamp.count == 1 && lamp.dx[0] == 0 && lamp.dy[0] == 0);
    // 足元が無い・削って何も残らない時も基点の 1 マス。
    shapes::Shape empty;
    shapes::FromFootprint(nullptr, Blocks, empty);
    assert(empty.count == 1);
    std::memset(fp, 0, sizeof(fp));
    Put(7, 7, 5); Put(7, 8, 5);
    shapes::FromFootprint(fp, Blocks, empty);
    assert(empty.count == 1);

    // カーソルの下の建物: 重なるか上下左右に隣り合う建物のうち、基点に一番近い物（同じなら重なる方）。
    town::Slot slots[town::Slots];
    for (auto &s : slots) s = {town::EmptyId, 0, 0};
    slots[3] = {1, 2, 1}; // ベンチ (2,1)-(3,1)
    slots[4] = {2, 3, 1}; // 街灯 (3,1)
    assert(shapes::Hovered(slots, ShapeOf, 2, 2) == 3); // (2,2) は (2,1) のベンチに隣り合う。基点が近いのもベンチ
    assert(shapes::Hovered(slots, ShapeOf, 3, 1) == 4); // 重なる 2 つのうち、基点との距離 0 の街灯
    assert(shapes::Hovered(slots, ShapeOf, 10, 10) == -1);
    std::puts("test_building_shapes: ok");
    return 0;
}
