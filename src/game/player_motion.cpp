#include "game/player_motion.hpp"

namespace gohan::game::player_motion {
Direction ReadDirection(const InputSnapshot &input, unsigned key, unsigned hotkey) {
    if (key == 0) {
        const auto buttons = input.buttons & ~hotkey;
        return {float(bool(buttons & (1u << 7))) - float(bool(buttons & (1u << 6))),
                float(bool(buttons & (1u << 5))) - float(bool(buttons & (1u << 4)))};
    }
    float x = key == 1 ? input.slide_x : input.cstick_x / 146.f;
    float y = key == 1 ? input.slide_y : input.cstick_y / 146.f;
    const auto clamp = [](float v) { return v < -1 ? -1.f : v > 1 ? 1.f : v; };
    x = clamp(x); y = clamp(y);
    if (x * x + y * y < .15f * .15f) return {};
    return {x, -y};
}
int Round8(float value) { return value >= .5f ? 1 : value <= -.5f ? -1 : 0; }
unsigned DirectionBits(int x, int z) { return (x < 0 ? 1u : x > 0 ? 2u : 0u) | (z < 0 ? 4u : z > 0 ? 8u : 0u); }
float GridCenter(int cell) { return 32.f * cell + 16; }
// ゲームが自分の印を置く計算（世界の座標 → 画素）の逆。
bool TouchCoordinates(const MapView &map, int x, int y, Direction &world) {
    constexpr float Acre = 512;
    const float right = float(x) - 160 - map.pane_x, up = 120 - float(y) - map.pane_y;
    const auto outside = [](float at, float centre, float half) { return at < centre - half || at > centre + half; };
    if (!(map.tile_w > 0) || !(map.tile_h > 0) || outside(right, map.centre_x, map.half_w) || outside(up, map.centre_y, map.half_h)) return false;
    world = {(right - map.offset_x + map.tile_w * map.columns / 2) * Acre / map.tile_w,
             (map.tile_h * map.rows / 2 + map.offset_y - up) * Acre / map.tile_w}; // ゲームは縦も横の大きさで割る
    return true;
}
} // namespace gohan::game::player_motion
