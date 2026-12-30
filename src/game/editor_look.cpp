#include "game/editor_look.hpp"
#include "core/utf.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace gohan::game::editor {
using namespace generated;
namespace {
NwLytPicture *Picture(lyt::ArcLayout &layout, const char *name) { return reinterpret_cast<NwLytPicture *>(layout.Find(name)); }
} // namespace
void Paint(NwLytPicture *p, unsigned index, const Colour &c) {
    if (!p || !p->material) return;
    std::memcpy(reinterpret_cast<std::uint8_t *>(p->material->colors) + 4 * index, c, 4);
    p->material->flags &= ~4u;
}
void Paint(NwLytPane *pane, const Colour &top, const Colour &bottom) {
    auto *box = reinterpret_cast<NwLytTextBox *>(pane);
    if (!box) return;
    std::memcpy(&box->top_color, top, 4);
    std::memcpy(&box->bottom_color, bottom, 4);
    box->dirty |= 1u;
}
void Text(lyt::ArcLayout &layout, const char *name, const char *text) {
    auto *box = reinterpret_cast<NwLytTextBox *>(layout.Find(name));
    if (!box) return;
    char16_t wide[40];
    const auto n = core::ToUtf16(text, wide, std::size(wide)).written;
    reinterpret_cast<nwlyt_TextBox_SetString_t>(nwlyt_TextBox_SetString_addr)(box, reinterpret_cast<const std::uint16_t *>(wide), 0, unsigned(n));
}
// 色はゲームの編集画面のボタンと同じ（使えない時の色だけ自前）。
void Dark(lyt::ArcLayout &layout, const char *base, Slab look) {
    static constexpr Colour low[] = {{55, 0, 35, 0}, {255, 70, 25, 0}, {125, 112, 108, 0}}, high[] = {{115, 75, 75, 255}, {255, 150, 55, 255}, {170, 158, 150, 255}};
    char name[12];
    for (int i = 0; i < 9; ++i) {
        std::snprintf(name, sizeof(name), "%sb%d%d", base, i / 3, i % 3);
        Paint(Picture(layout, name), 0, low[unsigned(look)]);
        Paint(Picture(layout, name), 1, high[unsigned(look)]);
    }
}
void Key(lyt::ArcLayout &layout, lyt::Arc &arc, const char *base, bool pressed) {
    char name[12];
    std::snprintf(name, sizeof(name), "%sb", base);
    lyt::SetTexture(Picture(layout, name), arc, pressed ? "KtpQweKey00on.bclim" : "KtpQweKey00.bclim");
}
void Common(lyt::ArcLayout &layout, const char *base, unsigned look, bool on) {
    static constexpr struct { Colour low, high, shade, top, bottom; } Looks[] = {
        {{0, 200, 195, 0}, {235, 255, 255, 255}, {215, 255, 255, 255}, {105, 45, 20, 255}, {35, 10, 0, 255}},
        {{255, 165, 40, 0}, {255, 245, 205, 255}, {255, 233, 170, 255}, {198, 95, 0, 255}, {208, 35, 0, 255}},
        {{103, 170, 185, 0}, {103, 170, 185, 255}, {215, 255, 255, 0}, {15, 115, 115, 255}, {15, 115, 115, 255}},
    };
    char name[12];
    for (const bool right : {false, true}) {
        std::snprintf(name, sizeof(name), "%sb%c", base, right ? 'R' : 'L');
        auto *picture = Picture(layout, name);
        Paint(picture, 0, Looks[look].low);
        Paint(picture, 1, Looks[look].high);
        // 押すと、つやの向きが半回転する
        const float from = right ? 80.0f / 128 : 0, to = from + 48.0f / 128, u0 = on ? 1 - from : from, u1 = on ? 1 - to : to, v0 = on ? 1.0f : 0.0f, v1 = 1 - v0;
        const float uv[4][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v1}};
        lyt::SetUv(picture, 0, uv);
    }
    std::snprintf(name, sizeof(name), "%sS", base);
    Paint(layout.Find(name), Looks[look].shade, Looks[look].shade);
    std::snprintf(name, sizeof(name), "%sT", base);
    Paint(layout.Find(name), Looks[look].top, Looks[look].bottom);
}
void Clip(NwLytPicture *p, float area_w, float area_h, float x, float y, float w, float h, float u, float v, float du, float dv) {
    const float l = std::max(x, 0.0f), t = std::max(y, 0.0f), r = std::min(x + w, area_w), b = std::min(y + h, area_h);
    const bool whole = l == x && t == y && r == x + w && b == y + h, turned = p->pane.rotate[2] != 0;
    const bool shown = r > l && b > t && (whole || !turned); // 回した絵は切れないので、全部入る時だけ出す
    lyt::SetVisible(&p->pane, shown);
    if (!shown) return;
    const float u0 = u + du * (l - x) / w, u1 = u + du * (r - x) / w, v0 = v + dv * (t - y) / h, v1 = v + dv * (b - y) / h;
    const float uv[4][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v1}};
    lyt::SetUv(p, 0, uv);
    lyt::SetSize(&p->pane, r - l, b - t);
    lyt::SetPosition(&p->pane, (l + r - area_w) / 2, (area_h - t - b) / 2);
}
} // namespace gohan::game::editor
