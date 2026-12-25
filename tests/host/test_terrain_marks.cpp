// 地形エディターの地図に出す建物の印: ゲームの地図の表と合うか。
#include "game/terrain_marks.hpp"
#include "game/town_buildings.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game;
using namespace gohan::game::terrain;

int main() {
    // 建物の番号ごとの印の枠は、別に調べた表がある。無し・家（固定の枠）・1 枚目・2 枚目の区別が、全部の番号で合う事。
    unsigned seen = 0;
    for (std::uint16_t id = 0; id < town::EmptyId; ++id) {
        const int kind = MarkOf(id, 2);
        const char pool = kind < 0 ? '-' : kind < 3 ? 'F' : kind < 22 ? 'A' : 'B';
        if (pool != town::rules::MapPool(id)) std::printf("%u: %c / %c\n", unsigned(id), pool, town::rules::MapPool(id));
        assert(pool == town::rules::MapPool(id));
        if (kind < 0) continue;
        ++seen;
        const auto look = LookOf(std::uint8_t(kind));
        assert(look.second == (pool == 'B') && look.column >= 0 && look.column < 4 && look.row >= 0 && look.row < 4);
    }
    assert(seen > 40);
    assert(MarkOf(2, 2) == 0 && MarkOf(1, 2) == 1 && MarkOf(12, 0) == 2 && MarkOf(88, 0) == 3);
    // 橋は同じ絵を 45 度ずつ回す
    assert(MarkOf(147, 0) == 22 && LookOf(22).turn == 0 && MarkOf(145, 0) == 23 && LookOf(23).turn == 45);
    assert(MarkOf(144, 0) == 24 && LookOf(24).turn == 90 && MarkOf(166, 0) == 25 && LookOf(25).turn == 135);
    assert(LookOf(24).column == 0 && LookOf(24).row == 0);
    const auto light = LookOf(27), work = LookOf(MarkWork);
    assert(light.second && light.column == 2 && light.row == 0 && light.right == 4 && light.up == 0);
    assert(work.second && work.column == 3 && work.row == 2 && work.up == 2);
    std::puts("terrain_marks OK");
}
