#pragma once
#include "game/grass_rules.hpp"
#include "game/patch_set.hpp"
#include <cstdint>
#include <span>
#include <vector>

// 地面の草の濃さ。1 マス 1 バイト（0 = 土、255 = 満ちた草）の表。屋外の地面は、部屋に入る時に VRAM へ写した物を描くので、
// 書いた後に写し直して、その場で見た目を変える。村の表はセーブの中なので、書いた値は残る。開発版だけ。ゲームのスレッドから呼ぶ。
namespace gohan::game::grass {
struct Painted {
    unsigned cells = 0;  // 書いたマス
    unsigned barren = 0; // 草の生えない地面なので飛ばしたマス
    unsigned shown = 0;  // 見た目を写し直した区画。0 なら、部屋を移るまで変わらない
};
bool Wire();
bool Ready(); // 今の部屋に草の表がある
bool CellAt(const float *world, Cell &cell);
bool Read(Cell cell, unsigned &value, unsigned &most); // most: その地面の上限。0 なら草は生えない
// 地面ごとの上限を超えない値で塗る。塗る前の全体を 1 回分だけ覚える。
Result Paint(const std::vector<Cell> &cells, unsigned value, Painted &painted);
Result PaintAll(unsigned value, Painted &painted);
// しばふエディター用。表の全体を、表の並びのまま読む。most は村の区画のマスだけの、地面ごとの上限（ほかは 0）。
bool Copy(std::span<std::uint8_t, Bytes> cells, std::span<std::uint8_t, Bytes> most);
// from と to で違うマスだけを、to の値にして見た目を変える。
Result Store(std::span<const std::uint8_t, Bytes> from, std::span<const std::uint8_t, Bytes> to, Painted &painted);
bool Keep(std::span<const std::uint8_t, Bytes> old); // Undo で戻る先を、この表にする
// 直前に塗る前へ戻す。覚えた物が無いか、部屋が変わっていれば NotReady。
Result Undo();
void Shutdown();
} // namespace gohan::game::grass
