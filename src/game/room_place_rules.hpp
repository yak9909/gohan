#pragma once
#include <algorithm>
#include <cstdint>

// 家具を出す空きマスを探す順（ハッピーホームデザイナーと同じ）。置けるかの判定は呼ぶ側が渡す。
namespace gohan::game::room_place::rules {
struct Bounds { int min_x, min_z, max_x, max_z; }; // 両端を含む
struct Spot {
    int x = 0, z = 0;
    unsigned rotation = 0;
    bool found = false;
};

// 床: 起点のまわりの 8 マス、その後 半径 2〜32 の輪を 8 方向同時に。quadrant は探し始める向き。
// try_cell(x, z) → 置けたか。
template <class Try> Spot SearchFloor(int x, int z, const Bounds &b, unsigned quadrant, Try try_cell) {
    if (b.min_x > b.max_x || b.min_z > b.max_z) return {};
    static constexpr std::int8_t Start[8][2] = {{0, 1}, {1, 0}, {0, 0}, {0, 0}, {1, 1}, {1, 1}, {1, 0}, {0, 1}};
    static constexpr std::int8_t Corner[8][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}, {0, 1}, {1, 0}, {0, -1}, {-1, 0}};
    static constexpr std::int8_t Edge[8][2] = {{-1, 0}, {0, -1}, {-1, 0}, {0, -1}, {1, 0}, {0, 1}, {1, 0}, {0, 1}};
    static constexpr bool CornerLast[8] = {false, false, true, true, false, false, true, true};
    constexpr int MaxRadius = 32;
    x = std::clamp(x, b.min_x, b.max_x);
    z = std::clamp(z, b.min_z, b.max_z);
    int order[8], cx[8], cz[8];
    for (unsigned i = 0; i < 8; ++i) {
        const int d = order[i] = int(((quadrant + i) & 3u) + (i >= 4 ? 4u : 0u));
        cx[i] = x + Start[d][0];
        cz[i] = z + Start[d][1];
    }
    for (unsigned i = 0; i < 8; ++i)
        if (try_cell(cx[i], cz[i])) return {cx[i], cz[i], 0, true};
    bool left = false, right = false, top = false, bottom = false; // 4 辺の外へ全部出たら終わり
    for (int radius = 2; radius <= MaxRadius; ++radius) {
        for (unsigned i = 0; i < 8; ++i) {
            cx[i] += Corner[order[i]][0];
            cz[i] += Corner[order[i]][1];
        }
        for (int j = 0; j < radius; ++j)
            for (unsigned i = 0; i < 8; ++i) {
                const int d = order[i];
                const int px = cx[i] + j * Edge[d][0], pz = cz[i] + j * Edge[d][1];
                left = left || px < b.min_x;
                right = right || px > b.max_x;
                top = top || pz < b.min_z;
                bottom = bottom || pz > b.max_z;
                if (left && right && top && bottom) return {};
                // 角を受け持つ向きは最後の 1 歩だけ（半径 2 は全部）。その先の角のマスも試す。
                if ((!CornerLast[d] || j == radius - 1 || radius == 2) && try_cell(px, pz)) return {px, pz, 0, true};
                if (!CornerLast[d]) continue;
                const int qx = px + Corner[d][0], qz = pz + Corner[d][1];
                if (qx >= 0 && qz >= 0 && try_cell(qx, qz)) return {qx, qz, 0, true};
            }
    }
    return {};
}

// 壁: 起点から 4 つの壁へ向かい、着いたら壁に沿って両側へ。preferred（向きのビット）の壁を先に探し、尽きたら残りも。
// try_cell(x, z, 向き) → 置けたか。
template <class Try> Spot SearchWall(int x, int z, const Bounds &b, unsigned preferred, Try try_cell) {
    if (b.min_x > b.max_x || b.min_z > b.max_z) return {};
    static constexpr std::uint8_t Rotation[8] = {3, 3, 1, 1, 0, 0, 2, 2};
    enum class Ray : std::uint8_t { Later, Active, Done };
    x = std::clamp(x, b.min_x, b.max_x);
    z = std::clamp(z, b.min_z, b.max_z);
    int cx[8], cz[8];
    Ray ray[8];
    int active = 0, done = 0;
    for (unsigned i = 0; i < 8; ++i) {
        cx[i] = x;
        cz[i] = z;
        ray[i] = preferred & (1u << Rotation[i]) ? Ray::Active : Ray::Later;
        active += ray[i] == Ray::Active;
    }
    bool later = active != 8;
    const auto live = [&](unsigned i) { return ray[i] == Ray::Active || ray[i + 1] == Ray::Active; };
    do {
        if (live(0)) {
            if (cx[0] <= b.max_x) { ++cx[0]; ++cx[1]; }
            else { if (cz[0] <= b.max_z) ++cz[0]; if (cz[1] >= b.min_z) --cz[1]; }
        }
        if (live(2)) {
            if (cx[2] >= b.min_x) { --cx[2]; --cx[3]; }
            else { if (cz[2] <= b.max_z) ++cz[2]; if (cz[3] >= b.min_z) --cz[3]; }
        }
        if (live(4)) {
            if (cz[4] >= b.min_z) { --cz[4]; --cz[5]; }
            else { if (cx[4] <= b.max_x) ++cx[4]; if (cx[5] >= b.min_x) --cx[5]; }
        }
        if (live(6)) {
            if (cz[6] <= b.max_z) { ++cz[6]; ++cz[7]; }
            else { if (cx[6] <= b.max_x) ++cx[6]; if (cx[7] >= b.min_x) --cx[7]; }
        }
        for (unsigned i = 0; i < 8; ++i) {
            if (ray[i] != Ray::Active) continue;
            // 縦も横も外へ出たら尽きた扱いだが、そのマスも 1 回は試す。
            if ((cx[i] < b.min_x || cx[i] > b.max_x) && (cz[i] < b.min_z || cz[i] > b.max_z)) {
                ray[i] = Ray::Done;
                ++done;
            }
            if (try_cell(cx[i], cz[i], unsigned(Rotation[i]))) return {cx[i], cz[i], Rotation[i], true};
        }
        if (later && done == active) {
            for (auto &r : ray) if (r == Ray::Later) r = Ray::Active;
            later = false;
        }
    } while (done != 8);
    return {};
}
} // namespace gohan::game::room_place::rules
