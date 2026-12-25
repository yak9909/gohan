#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

// カタログの上画面の見本の、見せ方と回し方の計算。ゲームに触れないので、PC で試験する。
namespace gohan::game::model_preview {
// 見せ方。ゲームのカタログは、身に着ける物をマネキンの頭に載せ、傘は開いて地面に置く。
// 台は、帽子用（A）とそのほか用（B）で形が違う。全身をおおう物（C）は、台を見せずに同じ所へ置く。
enum class Stage : std::uint8_t { Plain, StandA, StandB, StandC, Umbrella };
constexpr bool OnHead(Stage s) { return s == Stage::StandA || s == Stage::StandB || s == Stage::StandC; }
// アイテムの家具としての族と、種類の番号から。
constexpr Stage StageOfKind(unsigned family, unsigned kind) {
    if (family == 32) return Stage::Umbrella;
    if (family != 31) return Stage::Plain; // 道具・風船・花は、台を使わない
    return kind == 0x29 ? Stage::StandA : kind == 0x2B ? Stage::StandC : Stage::StandB;
}
// 材質が使う LUT のファイルの名前から。
inline Stage StageOfLut(const char *file) {
    struct Row { const char *name; Stage stage; };
    constexpr Row Rows[] = {{"Lut_cap", Stage::StandA}, {"Lut_hlmt", Stage::StandB}, {"Lut_acc", Stage::StandB}, {"Lut_umb", Stage::Umbrella}};
    for (const auto &row : Rows) if (file && !std::strcmp(file, row.name)) return row.stage;
    return Stage::Plain;
}

struct Bounds { std::array<float, 3> centre{}; float radius = 0; }; // 画面に収めるための、中心と半径（モデルの座標）
using Matrix = std::array<float, 12>;                               // 3x4、行の順

// 向き（四元数）。
struct Spin { float w = 1, x = 0, y = 0, z = 0; };
inline Spin Unit(Spin q) {
    const float n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return n > 1e-6f && std::isfinite(n) ? Spin{q.w / n, q.x / n, q.y / n, q.z / n} : Spin{};
}
// 軸（長さ 1）のまわりに angle（ラジアン）。
inline Spin About(float x, float y, float z, float angle) {
    const float s = std::sin(angle / 2);
    return {std::cos(angle / 2), x * s, y * s, z * s};
}
// b の後に a。
inline Spin Then(const Spin &a, const Spin &b) {
    return Unit({a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                 a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w});
}
// a から b へ t（0〜1）だけ、近い方の回り方で寄せる。
inline Spin Between(const Spin &a, const Spin &b, float t) {
    const float near = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z < 0 ? -t : t, keep = 1 - t;
    return Unit({a.w * keep + b.w * near, a.x * keep + b.x * near, a.y * keep + b.y * near, a.z * keep + b.z * near});
}
constexpr float Pi = 3.14159265f;
// 縦の軸で回した向き。65536 で 1 周。
inline Spin Upright(std::uint16_t angle) { return About(0, 1, 0, float(angle) * Pi / 32768); }
// カタログのカメラは、原点を上から約 24 度で見下ろす。画面で見たままに回すため、軸は画面の右・上・手前にする。
// across・down・roll は、画面の右へ・下へ・左回りに回す角度（ラジアン）。
inline Spin Nudge(float across, float down, float roll) {
    constexpr float Pitch = 4369 * Pi / 32768;
    const float c = std::cos(Pitch), s = std::sin(Pitch);
    return Then(About(0, s, c, roll), Then(About(0, c, -s, across), About(1, 0, 0, down)));
}

// ---- 置き方 ----
constexpr float Shown = 30;      // 台に載せない物の、揃える半径。カメラに縦に見えるのは原点から約 39 まで。下の名札をよけて収める
constexpr float Floor = -18;     // ゲームが、見本を置く高さ
constexpr float HeadLimit = 44, UmbrellaLimit = 48; // 元のモデルで一番大きい物が、ちょうど入る広さ。これより大きい物だけ縮める
// 台の骨の、品を載せる所。縦の軸で -30 度、続けて寝かせる向きに 90 度（品は +X が上のまま作ってある）。
inline Matrix HeadBone(Stage stage) {
    const float c = std::cos(Pi / 6), s = -std::sin(Pi / 6);
    return {0, -c, s, 0, 1, 0, 0, stage == Stage::StandC ? -1.0f : 0.0f, 0, s, c, 0};
}
inline std::array<float, 3> Apply(const Matrix &m, const std::array<float, 3> &p) {
    std::array<float, 3> out;
    for (unsigned r = 0; r < 3; ++r) out[r] = m[4 * r] * p[0] + m[4 * r + 1] * p[1] + m[4 * r + 2] * p[2] + m[4 * r + 3];
    return out;
}
// a の中に b を置く。
inline Matrix Within(const Matrix &a, const Matrix &b) {
    Matrix out;
    for (unsigned r = 0; r < 3; ++r) for (unsigned c = 0; c < 4; ++c)
        out[4 * r + c] = a[4 * r] * b[c] + a[4 * r + 1] * b[4 + c] + a[4 * r + 2] * b[8 + c] + (c == 3 ? a[4 * r + 3] : 0);
    return out;
}
inline float Scale(const Bounds &bounds, Stage stage) {
    if (stage == Stage::Plain) return Shown / bounds.radius;
    if (stage == Stage::Umbrella) return std::min(1.0f, UmbrellaLimit / bounds.radius);
    auto at = Apply(HeadBone(stage), bounds.centre);
    at[1] += Floor;
    return std::min(1.0f, HeadLimit / (std::sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]) + bounds.radius));
}
// 台（台に載せない物は、品）の行列。いつも原点を中心に回る。
inline Matrix Place(const Bounds &bounds, Stage stage, const Spin &q) {
    const float scale = Scale(bounds, stage);
    Matrix m{1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.w * q.z), 2 * (q.x * q.z + q.w * q.y), 0,
             2 * (q.x * q.y + q.w * q.z), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.w * q.x), 0,
             2 * (q.x * q.z - q.w * q.y), 2 * (q.y * q.z + q.w * q.x), 1 - 2 * (q.x * q.x + q.y * q.y), 0};
    for (auto &v : m) v *= scale;
    const std::array<float, 3> from = stage == Stage::Plain ? std::array<float, 3>{-bounds.centre[0], -bounds.centre[1], -bounds.centre[2]} : std::array<float, 3>{0, Floor, 0};
    const auto to = Apply(m, from);
    for (unsigned r = 0; r < 3; ++r) m[4 * r + 3] = to[r];
    return m;
}
} // namespace gohan::game::model_preview
