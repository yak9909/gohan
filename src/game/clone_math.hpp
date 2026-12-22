#pragma once
#include <cmath>
#include <cstring>

// 画面に固定して描く複製の、行列の計算。ゲームに触れない。3×4 は行の並び（回転と、4 列目が平行移動）。
namespace gohan::game::clone_math {
// 複製は、ゲームのカメラの遠い限り（1750）より遠くへ置いて世界では見えなくし、専用のカメラだけがそこを見る。
inline constexpr float HiddenHeight = -5000.0f, EyeHeight = 12.0f, Distance = 120.0f;
// 奥行きを手前へ寄せる係数。複製が世界の物に隠れない。
inline constexpr float DepthSqueeze = 0.01f;

struct Pose { // 上画面の画素と度
    float yaw = 0, pitch = 0, x = 200, y = 120;
    float zoom = 1; // ゲームのカメラに対する倍率
};
// 複製に当てる光。百分率。向きは光の来る側で、x は右・y は上・z は手前が正。
struct Light {
    int brightness = 100;                         // ほかの全部に掛ける
    int x = -30, y = -40, z = 100;
    int ambient = 35, light_ambient = 15, diffuse = 50, specular = 15, sky = 20;
    unsigned Level(int percent) const {           // 0〜255
        const float v = float(percent) * float(brightness) / 10000.0f * 255.0f + 0.5f;
        return v <= 0 ? 0u : v >= 255 ? 255u : unsigned(v);
    }
};
// 体の行列: 向きを変えてから傾ける。傾きが正だと頭が見ている側へ倒れる。
inline void Body(const Pose &pose, float (&out)[12]) {
    constexpr float Radian = 3.14159265f / 180.0f;
    const float cy = std::cos(pose.yaw * Radian), sy = std::sin(pose.yaw * Radian);
    const float cx = std::cos(pose.pitch * Radian), sx = std::sin(pose.pitch * Radian);
    const float m[12] = {cy, 0, sy, 0, sx * sy, cx, -sx * cy, HiddenHeight, -cx * sy, sx, cx * cy, 0};
    std::memcpy(out, m, sizeof(m));
}
// ゲームのカメラの投影から要る 4 つ（縦と横の倍率、奥行きの行）。メニューの 3D のカメラは使えないので、世界のカメラの値を覚えて使う。
struct Lens {
    float vertical = 0, horizontal = 0, depth = 0, depth_offset = 0;
    bool Read(const float (&projection)[4][4]) {
        const Lens l{projection[0][1], -projection[1][0], projection[2][2], projection[2][3]};
        if (!(l.vertical > 0.1f && l.horizontal > 0.1f && l.depth_offset > 0)) return false;
        *this = l;
        return true;
    }
    bool Valid() const { return depth_offset > 0; }
};
inline void View(float (&out)[3][4]) {
    const float v[3][4] = {{1, 0, 0, 0}, {0, 1, 0, -(HiddenHeight + EyeHeight)}, {0, 0, 1, -Distance}};
    std::memcpy(out, v, sizeof(v));
}
// 液晶は 90 度回っているので、縦と横が入れ替わる。奥行きに比例する列で、中心を (x, y) へずらす。
inline void Projection(const Lens &lens, const Pose &pose, float (&out)[4][4]) {
    const float p[4][4] = {{0, pose.zoom * lens.vertical, -(1 - pose.y / 120), 0},
                           {-pose.zoom * lens.horizontal, 0, -(1 - pose.x / 200), 0},
                           {0, 0, DepthSqueeze * lens.depth, DepthSqueeze * lens.depth_offset},
                           {0, 0, -1, 0}};
    std::memcpy(out, p, sizeof(p));
}
inline void Multiply(const float (&a)[3][4], const float (&b)[3][4], float (&out)[3][4]) {
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 4; ++c) out[r][c] = a[r][0] * b[0][c] + a[r][1] * b[1][c] + a[r][2] * b[2][c] + (c == 3 ? a[r][3] : 0);
}
// 回転と平行移動だけの行列の逆。
inline void Invert(const float (&m)[3][4], float (&out)[3][4]) {
    for (unsigned r = 0; r < 3; ++r) {
        for (unsigned c = 0; c < 3; ++c) out[r][c] = m[c][r];
        out[r][3] = -(m[0][r] * m[0][3] + m[1][r] * m[1][3] + m[2][r] * m[2][3]);
    }
}
// 専用のカメラから見た光の来る向き light を、ゲームが -(ゲームの view × 向き) で送る値の元へ直す。
inline void LightDirection(const float (&game_view)[3][4], float x, float y, float z, float (&out)[3]) {
    float length = std::sqrt(x * x + y * y + z * z);
    if (length < 0.001f) { x = y = 0; z = length = 1; } // 向きが無ければ手前から
    for (unsigned j = 0; j < 3; ++j) out[j] = -(game_view[0][j] * x + game_view[1][j] * y + game_view[2][j] * z) / length;
}
} // namespace gohan::game::clone_math
