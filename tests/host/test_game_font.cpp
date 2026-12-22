// ゲームの書体の表を読む窓口（game/game_font）の試験。書体の資源を 1 つの領域の中に組み立てる。
#include "font_fixture.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>

using namespace gohan::game;
using namespace gohan::game::generated;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

using font_fixture::Font;

int main() {
    Font f;
    GameFontMetrics m;
    CHECK(m.Bind(&f.res));
    CHECK(m.Glyph(U'A') == 10);
    CHECK(m.Glyph(U'C') == 12);
    CHECK(m.Glyph(U'あ') == 20);
    CHECK(m.Glyph(U'い') == 22);         // 0x3044（表の 3 つ目）
    CHECK(m.Glyph(U'ぃ') == 0);          // 0x3043 は表で字形なし → 代わりの字形
    CHECK(m.Glyph(U'ぃ', false) == -1);
    CHECK(m.Glyph(U'漢') == 30);
    CHECK(m.Glyph(U'字') == 31);
    CHECK(m.Glyph(U'Z') == 0);           // どの表にも無い → 代わりの字形
    CHECK(m.Glyph(0x1F600) == -1);       // BMP 外
    CHECK(m.Drawable(U'A'));
    CHECK(!m.Drawable(U'Z'));
    CHECK(m.RawAdvance(10) == 9);
    CHECK(m.RawAdvance(22) == 15);
    CHECK(m.RawAdvance(5) == 7);         // どの CWDH にも無い → 既定の送り幅
    CHECK(std::fabs(m.Advance(U'あ', 225) - 9.0f) < 1e-4f);   // 16 × 9/16
    CHECK(std::fabs(m.Advance(U'B', 400) - 10.0f) < 1e-4f);
    CHECK(m.LineFeed() == 20 && m.Height() == 16 && m.Width() == 16);

    // 壊れた資源は拒む
    Font bad;
    std::memcpy(bad.b.data, "XXXX", 4);
    GameFontMetrics m2;
    CHECK(!m2.Bind(&bad.res));
    CHECK(m2.Glyph(U'A') == -1);
    // 資源の外を指す表は読まない
    Font out;
    NwFontCmap outside{};
    outside.first_character = 0x30; outside.last_character = 0x39;
    out.info->cmap = &outside;
    GameFontMetrics m3;
    CHECK(m3.Bind(&out.res));
    CHECK(m3.Glyph(U'5') == -1);
    // 循環した連結で止まる
    Font loop;
    loop.info->cmap->next->next->next = loop.info->cmap; // 末尾 → 先頭
    GameFontMetrics m4;
    CHECK(m4.Bind(&loop.res));
    CHECK(m4.Glyph(U'Z') == -1);
    CHECK(!m.Bind(nullptr));

    std::printf(failures ? "test_game_font: %d failures\n" : "test_game_font: ok\n", failures);
    return failures ? 1 : 0;
}
