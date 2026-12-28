#pragma once
#include "game/generated/api.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace gohan::game::map_players {
struct Point { float x, y; };
struct View {
    float columns, rows, tile_w, tile_h, offset_x, offset_y;
    float centre_x, centre_y, half_w, half_h;
    bool narrow;
};
// 純正の自分の印と同じ四捨五入・画面内の制限。地図の親の移動は行列側で扱う。
inline bool Project(const View &v, float x, float z, Point &out) {
    const float values[] = {v.columns, v.rows, v.tile_w, v.tile_h, v.offset_x, v.offset_y,
        v.centre_x, v.centre_y, v.half_w, v.half_h, x, z};
    for (float f : values) if (!std::isfinite(f) || std::fabs(f) > 65536.f) return false;
    if (v.tile_w < 1.f || v.tile_w > 512.f || v.tile_h < 1.f || v.tile_h > 512.f ||
        v.columns <= 0.f || v.rows <= 0.f || v.half_w < 2.f || v.half_h < 2.f || v.columns > 128.f || v.rows > 128.f)
        return false;
    const float divisor = 512.f / v.tile_w;
    // VCVT.S32.F32 はゼロ方向。負の座標でも床関数に変えない。
    const auto px = static_cast<int>(x / divisor + .5f);
    const auto pz = static_cast<int>(z / divisor + .5f);
    const float right = (px - .5f * v.tile_w * v.columns + v.offset_x) * (v.narrow ? .8f : 1.f);
    const float up = .5f * v.tile_h * v.rows - pz + v.offset_y;
    out = {std::clamp(right, v.centre_x - v.half_w + 1.f, v.centre_x + v.half_w - 3.f),
        std::clamp(up, v.centre_y - v.half_h + 2.f, v.centre_y + v.half_h - 2.f)};
    return true;
}
// N_All の親の線形部分で、部品内位置の差を描画行列の平行移動へ変換する。
inline void Shift(float (&matrix)[3][4], const float (&parent)[3][4], Point delta) {
    for (unsigned i = 0; i < 3; ++i) matrix[i][3] += parent[i][0] * delta.x + parent[i][1] * delta.y;
}
inline bool OverlapsOwn(Point peer, Point own, float width, float height) {
    return std::fabs(peer.x - own.x) < width && std::fabs(peer.y - own.y) < height;
}
// 頂点色のバイト順は R,G,B,A。元の濃淡と透明度は残す。
constexpr std::uint32_t Tints[] = {0x00E870FFu, 0x00FFE35Au, 0x0058B7FFu, 0x00E07BDBu};
constexpr std::uint32_t Tint(std::uint32_t original, unsigned slot) {
    if (slot >= 4) return original;
    auto color = original & 0xFF000000u;
    for (unsigned shift = 0; shift < 24; shift += 8)
        color |= (((original >> shift & 255u) * (Tints[slot] >> shift & 255u) + 127u) / 255u) << shift;
    return color;
}
// 実際の描画で使う非所有コピー。CPU の行列・色・UV 値と材質見出しだけを写す。
inline void Clone(const generated::NwLytPicture &source, const float (&parent)[3][4], Point delta, unsigned slot,
                  generated::NwLytPicture &picture, generated::NwLytMaterial &material) {
    material = *source.material;
    picture = source;
    picture.material = &material;
    Shift(picture.pane.global_mtx, parent, delta);
    for (auto &color : picture.vertex_colors) color = Tint(color, slot);
}
// 同じ純正の絵の種類13。元の絵のUVは0〜1/4、種類アニメの平行移動は(1/4,3/4)。
// 他の地図で本人印が無くても、この純正のテクスチャから同じ領域を使う。
inline void OwnIconUV(generated::NwLytPicture &picture, generated::NwLytMaterial &material) {
    picture.uv_output_count = 1;
    picture.uv_calculated = 1;
    picture.uv_output[0][0] = .25f;
    picture.uv_output[0][1] = .25f; // GPUのVは反転
    picture.uv_output[0][2] = .5f;
    picture.uv_output[0][3] = 0.f;
    material.flags |= 4u;
}
inline constexpr unsigned FollowingReserve = 262144; // 後から描く既存の地図・通知のための余地
struct PeerState { unsigned own, slot, mask, room, peer_room, actor_slot, state; bool remote, active; };
constexpr bool Eligible(const PeerState &s) {
    return s.own < 4 && s.slot < 4 && s.slot != s.own && (s.mask & (1u << s.slot)) && s.room < 0xA5 &&
           s.peer_room == s.room && s.actor_slot == s.slot && s.remote && s.active && s.state && s.state != 2 && s.state != 3;
}
// 純正の印の記録枠は 4096 B。1画像ごとに同程度を保守的に見込み、開始/終端の shader prefix/suffix を足す。
constexpr unsigned DrawReserve(unsigned count, unsigned prefix, unsigned suffix) {
    return count && count <= 3 && prefix <= 16384 && suffix <= 16384 ? 4096 * count + prefix + suffix + 8192 : 0;
}
constexpr bool Fits(std::uintptr_t cursor, std::uintptr_t end, unsigned need) {
    return need && cursor && !(cursor & 3) && end >= cursor && end - cursor >= need;
}
} // namespace gohan::game::map_players
