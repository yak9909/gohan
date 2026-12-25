#pragma once

// 草の表の並びと、ブラシの形。ゲームに触らない（PC で試験する）。
namespace gohan::game::grass {
inline constexpr int Side = 128;                     // 外周のエーカーも含む、部屋のマスの数
inline constexpr int Bytes = Side * Side;            // 1 マス 1 バイト
inline constexpr int TownWidth = 112, TownHeight = 96; // 村の区画（7×6）が使うマス
struct Cell { int x = 0, z = 0; };
// 8×8 のまとまりの中の並び（GPU の絵と同じ）。
constexpr int Morton(int x, int y) {
    int at = 0;
    for (int b = 0; b < 3; ++b) at |= (x >> b & 1) << 2 * b | (y >> b & 1) << (2 * b + 1);
    return at;
}
// 幅 width の絵の (x, y) が、何番目に入っているか。草の表は幅 Side の絵と同じ並び。
constexpr int Tiled(int x, int y, int width) { return (y / 8 * (width / 8) + x / 8) * 64 + Morton(x & 7, y & 7); }
constexpr int Index(int x, int z) { return Tiled(x, z, Side); }

inline constexpr int MaxBrush = 15;
// 直径 size のブラシの、左上から (i, j) のマスが入るか。3 以上は丸い。
constexpr bool InBrush(int size, int i, int j) {
    if (i < 0 || j < 0 || i >= size || j >= size) return false;
    if (size < 3) return true;
    const int x = 2 * i - (size - 1), y = 2 * j - (size - 1);
    return x * x + y * y <= size * size + 1;
}
constexpr int BrushStart(int centre, int size) { return centre - (size - 1) / 2; } // 真ん中のマスから、左上のマス
} // namespace gohan::game::grass
