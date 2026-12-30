#pragma once
#include "game/villager_walk.hpp"
#include <cstdint>
#include <initializer_list>

// 住民の仕事の、ゲームに触らない計算: 近いマスの順、オノの打数、通信の知らせの形。PC で試験する。
namespace gohan::game::villager {
// center を中心に、rings 周目までのマスの数。
constexpr int CellsWithin(int rings) { return (2 * rings + 1) * (2 * rings + 1); }
// center から内側の周の順に数えて index 番目のマス。0 は center。
constexpr Cell Nearby(Cell center, int index) {
    int ring = 0;
    while (index >= CellsWithin(ring)) ++ring;
    if (!ring) return center;
    const int at = index - CellsWithin(ring - 1), side = at / (2 * ring), step = at % (2 * ring);
    switch (side) {
    case 0: return {center.x - ring + step, center.y - ring};
    case 1: return {center.x + ring, center.y - ring + step};
    case 2: return {center.x + ring - step, center.y + ring};
    default: return {center.x - ring, center.y + ring - step};
    }
}
// 上下左右に何マス分か。
constexpr int Steps(Cell a, Cell b) { return (a.x > b.x ? a.x - b.x : b.x - a.x) + (a.y > b.y ? a.y - b.y : b.y - a.y); }
// 対象のとなりの 4 マスのうち、立てる所までの一番短い Steps。どこにも立てなければ Unreachable。
constexpr int Unreachable = 1023;
template <class Open> constexpr int Approach(Cell target, Cell from, Open open) {
    int best = Unreachable;
    for (const Cell side : {Cell{0, 1}, Cell{-1, 0}, Cell{1, 0}, Cell{0, -1}}) {
        const Cell cell{target.x + side.x, target.y + side.y};
        if (const int steps = Steps(cell, from); steps < best && open(cell)) best = steps;
    }
    return best;
}
// 近い順に並べる値。となりのマスまで、対象のマスまで、の順に比べる。
template <class Open> constexpr int Nearness(Cell target, Cell from, Open open) { return Approach(target, from, open) * 256 + Steps(target, from); }
constexpr int Distance(Cell a, Cell b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); }

// 木ごとの打数は、村の内側（16 マス目から、横 80 マス）を 2 ビットずつ詰めた表にある。
struct HitCell { unsigned word, shift; };
constexpr unsigned HitWords = 320;
constexpr bool FindHits(Cell tree, HitCell &out) {
    const int index = tree.x + 80 * tree.y - 1296;
    if (tree.x < 16 || tree.x >= 96 || index < 0 || unsigned(index) >= HitWords * 16) return false;
    out = {unsigned(index) / 16, 2 * (unsigned(index) & 15)};
    return true;
}
// 次の 1 打で倒れるか。need は木の定義にある回数で、4 以上は 1 少ない。
constexpr bool FellsNext(int need, unsigned hits) { return (need >= 4 ? need - 1 : need) <= int(hits) + 1; }

struct ItemWord { std::uint16_t id = 0x7FFE, flags = 0; };
constexpr ItemWord UnpackItem(std::uint32_t word) { return {std::uint16_t(word), std::uint16_t(word >> 16)}; }
constexpr std::uint32_t PackItem(ItemWord word) { return std::uint32_t(word.id) | (std::uint32_t(word.flags) << 16); }
// 「このマスの品を消した」の知らせ。受けた側は、同じ品がまだあればマスを空にして絵も消す。
struct EraseNotice { ItemWord item; std::uint8_t room, x, y, unused; };
// 「このマスへ品を置く」の知らせ。
struct PlaceNotice {
    ItemWord from, to, show;
    std::uint8_t kind_player, stage, flags, unused[3], room, x, y, end;
};
static_assert(sizeof(EraseNotice) == 8 && sizeof(PlaceNotice) == 22);
constexpr std::uint8_t PlaceGrow = 0x0D, PlacePlant = 0x0C; // その場で大きくなって出る / 植えた時の動きで出る
constexpr std::uint8_t StageApply = 3;                      // 受けた側がすぐ行う段
constexpr EraseNotice MakeErase(ItemWord item, std::uint8_t room, Cell cell) {
    return {item, room, std::uint8_t(cell.x), std::uint8_t(cell.y), 0};
}
constexpr PlaceNotice MakePlace(ItemWord item, unsigned player, std::uint8_t room, Cell cell) {
    return {{}, item, {}, std::uint8_t(PlaceGrow << 2 | (player & 3)), std::uint8_t(StageApply << 2), 0, {}, room,
            std::uint8_t(cell.x), std::uint8_t(cell.y), 0};
}
} // namespace gohan::game::villager
