#pragma once
#include "game/input_hook.hpp"

namespace gohan::game::player_motion {
struct Direction { float x = 0, z = 0; };
Direction ReadDirection(const InputSnapshot &, unsigned key, unsigned hotkey);
int Round8(float value);
unsigned DirectionBits(int x, int z);
float GridCenter(int cell);
// 下画面に出ている地図の、ゲームが印を置く時に使う値。画面の真ん中が原点で、縦は上が正。
struct MapView {
    float tile_w = 0, tile_h = 0, columns = 0, rows = 0, offset_x = 0, offset_y = 0; // 1 区画の画素、区画の数、置き場のずれ
    float pane_x = 0, pane_y = 0;                                                    // 地図の部品の今の位置（一覧を開くと動く）
    float centre_x = 0, centre_y = 0, half_w = 0, half_h = 0;                        // 印を置いてよい範囲。部品の中の位置
};
bool TouchCoordinates(const MapView &, int x, int y, Direction &world);
bool MapCoordinates(int x, int y, Direction &world);
bool Wire();
} // namespace gohan::game::player_motion
