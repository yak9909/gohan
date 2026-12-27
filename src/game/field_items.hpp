#pragma once
#include <cstdint>

// 村のアイテムのマスを読む・置く・消す（マップエディター）。全部ゲームのスレッドから呼ぶ。
// マスの値は上位の旗ごとの 32 ビット（最上位ビット = 埋まっている、下位 15 ビット = アイテム）。
namespace gohan::game::field_items {
// マスの値。村の外・村の表が無い時は false。
bool Read(int x, int y, std::uint32_t &value);
// 空きのマスにだけ置く（上位の旗は 0）。書いた後、村の物体の表があればそのマスの作り直しを頼む。置いたら true。
bool Place(int x, int y, std::uint16_t item);
// 値（旗ごと）をそのまま書き、作り直しを頼む（持ち上げた物を置く時。空きかは呼ぶ側が決める）。村の外なら false。
bool Put(int x, int y, std::uint32_t value);
// アイテムを消す（ゲームの消し方。記録を残し、マスの作り直しを頼む）。空きなら何もしない。
bool Erase(int x, int y);
// ゲームの分類（区分の番号と、花の区分か）。
unsigned Category(std::uint32_t value);
bool IsFlower(unsigned category);
// 村で、飛ぶ物・出る物としてのモデルを作れるか。空（0x7FFE）・無い番号・モデルの無い物は false。
// 作れない物で落とす演出を始めると、ゲームは、無いモデルの大きさを変えようとして止まる。村の屋外にいる間に呼ぶ。
bool HasModel(std::uint16_t item);
// アイテムのあるエーカーの範囲（エーカーの番号、両端を含む）。取れなければ false。
bool Acres(int &x0, int &y0, int &x1, int &y1);
// 建物表の各建物の衝突判定のマス（公共事業エディターと同じ形）を out へ、最大 capacity。書いた数を返す。
struct Cell { std::uint8_t x, y; };
unsigned BuildingCells(Cell *out, unsigned capacity);
} // namespace gohan::game::field_items
