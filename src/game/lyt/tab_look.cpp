#include "game/lyt/tab_look.hpp"
#ifdef GOHAN_DEV
#include <cmath>
#include <cstdio>
#include <cstring>

namespace gohan::game::lyt {
namespace {
generated::NwLytPane *Part(ArcLayout &layout, const char *format, int i) {
    char name[8];
    std::snprintf(name, sizeof(name), format, i);
    return layout.Find(name);
}
} // namespace
void ShowTab(ArcLayout &layout, int i, int colour, bool on, bool pressed) {
    constexpr std::uint32_t Dark[] = {0xFF223AA8, 0xFF9C5F13, 0xFF666A0B, 0xFF187A3D, 0xFF0A5796}, White = 0xFFFFFFFF, Glow = 0xFFF0FDFF;
    constexpr std::uint32_t Edge[] = {0xFF344AB0, 0xFFA86F1F, 0xFF787A12, 0xFF28844A, 0xFF1A69A8};
    if (auto *group = Part(layout, "tb%d", i)) SetPosition(group, group->translate[0], pressed ? -2.0f : 0.0f);
    SetVisible(Part(layout, "w%d", i), on);
    SetVisible(Part(layout, "s%d", i), on);
    SetVisible(Part(layout, "t%d", i), !on);
    const auto paint = [&](const char *format, std::uint32_t c) {
        auto *box = reinterpret_cast<generated::NwLytTextBox *>(Part(layout, format, i));
        if (!box) return;
        std::memcpy(&box->top_color, &c, 4);
        std::memcpy(&box->bottom_color, &c, 4);
        box->dirty |= 1;
    };
    paint("x%d", on ? Dark[colour] : White);
    paint("y%d", on ? Glow : Edge[colour]);
}
void FlowTab(ArcLayout &layout, int i, unsigned time, float w, float h) {
    // 8×8 の素材を 45 度・4 倍で敷き、40 フレームで 1 周（ゲームと同じ）。
    constexpr unsigned Frames = 40;
    const float go = float(time % Frames) / Frames, c = std::cos(3.14159265f / 4) * 4;
    const float corner[4][2] = {{0, 0}, {w / 32, 0}, {0, h / 32}, {w / 32, h / 32}};
    float uv[4][2];
    for (unsigned k = 0; k < 4; ++k) {
        const float u = corner[k][0] - .5f, v = corner[k][1] - .5f;
        uv[k][0] = (u - v) * c + .5f - go;
        uv[k][1] = (u + v) * c + .5f - go;
    }
    SetUv(reinterpret_cast<generated::NwLytPicture *>(Part(layout, "s%d", i)), 1, uv);
}
} // namespace gohan::game::lyt
#endif
