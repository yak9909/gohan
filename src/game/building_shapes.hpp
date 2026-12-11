#pragma once
#include "game/town_buildings.hpp"
#include <cstdint>

// 建物の衝突判定の形（エディターのカーソルと「どの建物の上か」に使う）。
// 足元データ（Strc/data/<名>.bin。16 × 16 マス × 10 B、基点は行 7・列 7、バイト 8 が属性）で属性を書くマスのうち
// 「花を植えられない」マス。それが 1 マスも無ければ、足元の範囲を上下左右 1 マスずつ削った四角。
// 何も残らなければ基点の 1 マス。名前の無い建物（家）は、村にある実物の足元をゲームから写す。
namespace gohan::game::shapes {
inline constexpr unsigned FootprintBytes = 2560, MaxCells = 64;
struct Shape {
    std::uint8_t count = 0;
    std::int8_t dx[MaxCells]{}, dy[MaxCells]{};
    bool Covers(int ax, int ay, int x, int y) const {
        for (unsigned i = 0; i < count; ++i) if (ax + dx[i] == x && ay + dy[i] == y) return true;
        return false;
    }
};
// 計算だけ（PC でも試す）。blocks は属性コードが「花を植えられない」か。
void FromFootprint(const std::uint8_t *footprint, bool (*blocks)(std::uint8_t), Shape &out);
// 衝突判定のマスがカーソルに重なるか上下左右に隣り合う建物のうち、基点とのマンハッタン距離が一番近い物
// （同じ距離なら重なっている方）。無ければ -1。
int Hovered(const town::Slot (&slots)[town::Slots], const Shape *(*shape_of)(std::uint16_t), int x, int y);

// ゲーム（ゲームのスレッド）。形は使う時に作業のスレッドで読み、読み終わるまでは基点の 1 マス。
const Shape &ShapeOf(std::uint16_t id);
void Preload(std::uint16_t id); // 先に読み始める（村にある種類など）
unsigned Revision();            // 形を読み終えるたびに進む番号（読み終えた形でカーソルを置き直すため）
void ForgetFailed();            // 読めなかった形を捨てる（エディターを閉じる時。開き直した時に読み直す）
} // namespace gohan::game::shapes
