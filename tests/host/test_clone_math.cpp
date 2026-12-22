// プレイヤーの複製の行列: 立ち位置と、画面の決まった所に映ること、法線の行列の直し。
#include "game/clone_math.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace gohan::game::clone_math;

namespace {
bool Near(float a, float b, float slack = 0.01f) { return std::fabs(a - b) < slack; }
struct Pixel { float x, y, depth; };
// 体の中の点が映る上画面の画素。液晶は 90 度回っているので、画面の縦が 1 つ目の成分になる。
Pixel Project(const Pose &pose, const Lens &lens, float x, float y, float z) {
    float body[12], view[3][4], projection[4][4], world[4] = {0, 0, 0, 1}, eye[4] = {0, 0, 0, 1}, clip[4]{};
    Body(pose, body);
    View(view);
    Projection(lens, pose, projection);
    const float point[4] = {x, y, z, 1};
    for (unsigned r = 0; r < 3; ++r) for (unsigned c = 0; c < 4; ++c) world[r] += body[r * 4 + c] * point[c];
    for (unsigned r = 0; r < 3; ++r) for (unsigned c = 0; c < 4; ++c) eye[r] += view[r][c] * world[c];
    for (unsigned r = 0; r < 4; ++r) for (unsigned c = 0; c < 4; ++c) clip[r] += projection[r][c] * eye[c];
    assert(clip[3] > 0);
    return {200 - 200 * clip[1] / clip[3], 120 - 120 * clip[0] / clip[3], clip[2] / clip[3]};
}
} // namespace

int main() {
    // ゲームのカメラの形: 縦と横が入れ替わり、奥行きは近い所で 0、遠い所で -1。
    const float game[4][4] = {{0, 4, 0, 0}, {-2.4f, 0, 0, 0}, {0, 0, 1.0294f, 51.47f}, {0, 0, -1, 0}};
    Lens lens;
    assert(!lens.Valid() && lens.Read(game) && lens.Valid() && Near(lens.vertical, 4) && Near(lens.horizontal, 2.4f));
    const float menu[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    assert(!lens.Read(menu) && Near(lens.vertical, 4)); // 読めない形なら、前の値のまま

    // 見る高さの点は、どの向きでも決めた画素に映る。
    for (float yaw : {0.0f, 90.0f, 200.0f}) {
        const auto p = Project({.yaw = yaw, .pitch = 0, .x = 200, .y = 170, .zoom = 0.6f}, lens, 0, EyeHeight, 0);
        assert(Near(p.x, 200) && Near(p.y, 170) && Near(p.depth, -0.006f, 0.0005f));
    }
    const Pose stand{.yaw = 0, .pitch = 0, .x = 200, .y = 170, .zoom = 0.6f};
    assert(Project(stand, lens, 0, 20, 0).y < 170 && Project(stand, lens, 0, 0, 0).y > 170); // 頭が上
    const float right = Project(stand, lens, 5, EyeHeight, 0).x, left = Project(stand, lens, -5, EyeHeight, 0).x;
    assert(right > 200 && left < 200);
    Pose side = stand;
    side.yaw = 90; // 正面（+Z）が、画面の右を向く
    assert(Project(side, lens, 0, EyeHeight, 5).x > 200);

    // 回転と平行移動の逆。
    float body[12], m[3][4], inverse[3][4], one[3][4];
    Body({.yaw = 33, .pitch = 10}, body);
    std::memcpy(m, body, sizeof(m));
    Invert(m, inverse);
    Multiply(m, inverse, one);
    for (unsigned r = 0; r < 3; ++r) for (unsigned c = 0; c < 4; ++c) assert(Near(one[r][c], r == c ? 1.0f : 0.0f));

    // 光の向きは、ゲームの式 -(view × 向き) を通すと、頼んだ向きの単位ベクトルになる。
    float light[3];
    LightDirection(m, -0.3f, -0.4f, 1.0f, light);
    const float want[3] = {-0.3f, -0.4f, 1.0f}, length = std::sqrt(1.25f);
    for (unsigned r = 0; r < 3; ++r) assert(Near(-(m[r][0] * light[0] + m[r][1] * light[1] + m[r][2] * light[2]), want[r] / length));
    LightDirection(m, 0, 0, 0, light); // 向きが無ければ手前から
    assert(Near(-(m[2][0] * light[0] + m[2][1] * light[1] + m[2][2] * light[2]), 1));
    // 既定の明るさ。
    const Light plain;
    assert(plain.Level(plain.ambient) == 89 && plain.Level(plain.light_ambient) == 38 && plain.Level(plain.diffuse) == 128 &&
           plain.Level(plain.specular) == 38 && plain.Level(plain.sky) == 51);
    const Light twice{.brightness = 200};
    assert(twice.Level(50) == 255 && twice.Level(200) == 255 && twice.Level(0) == 0);
    std::puts("clone_math: ok");
}
