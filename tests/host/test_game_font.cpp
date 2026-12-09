// ゲームの書体の表を読む窓口（game/game_font）の試験。書体の資源を 1 つの領域の中に組み立てる。
#include "game/game_font.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>

using namespace gohan::game;
using namespace gohan::game::generated;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
struct Builder {
    alignas(16) unsigned char data[4096]{};
    std::size_t used = 16;
    template <class T> T *Put(std::size_t extra = 0) {
        used = (used + 7) / 8 * 8;
        auto *p = reinterpret_cast<T *>(data + used);
        used += sizeof(T) + extra;
        return p;
    }
    void Seal() {
        std::memcpy(data, "CFNU", 4);
        const std::uint32_t size = static_cast<std::uint32_t>(used);
        std::memcpy(data + 12, &size, 4);
    }
};

// 字形: 'A'(0x41)〜'C' は連続（字形 10〜12）、'あ' は表、'漢' は組。代わりの字形は 0。
struct Font {
    Builder b;
    NwFontResFont res{};
    NwFontFinf *info = nullptr;
    Font() {
        info = b.Put<NwFontFinf>();
        info->line_feed = 20;
        info->alternate_glyph = 0;
        info->default_widths.char_width = 7;
        info->height = 16;
        info->width = 16;
        auto *linear = b.Put<NwFontCmap>(2);
        linear->first_character = 0x41; linear->last_character = 0x43; linear->method = 0;
        const std::uint16_t first = 10;
        std::memcpy(reinterpret_cast<unsigned char *>(linear) + sizeof(NwFontCmap), &first, 2);
        auto *table = b.Put<NwFontCmap>(2 * 3);
        table->first_character = 0x3042; table->last_character = 0x3044; table->method = 1;
        const std::uint16_t glyphs[3] = {20, 0xFFFF, 22}; // あ・ぃ（字形なし）・い
        std::memcpy(reinterpret_cast<unsigned char *>(table) + sizeof(NwFontCmap), glyphs, sizeof(glyphs));
        auto *scan = b.Put<NwFontCmapScanPrefix>(sizeof(NwFontCmapScanPair) * 2);
        scan->cmap.first_character = 0x4E00; scan->cmap.last_character = 0x9FFF; scan->cmap.method = 2;
        scan->pair_count = 2;
        scan->pairs[0] = {0x5B57, 31}; // 字
        scan->pairs[1] = {0x6F22, 30}; // 漢
        linear->next = table; table->next = &scan->cmap; scan->cmap.next = nullptr;
        info->cmap = linear;
        auto *w1 = b.Put<NwFontCwdh>(sizeof(NwFontCharWidths) * 3);
        w1->first_glyph = 10; w1->last_glyph = 12;
        w1->widths[0] = {0, 9, 9}; w1->widths[1] = {0, 10, 10}; w1->widths[2] = {0, 11, 11};
        auto *w2 = b.Put<NwFontCwdh>(sizeof(NwFontCharWidths) * 3);
        w2->first_glyph = 20; w2->last_glyph = 22;
        w2->widths[0] = {0, 16, 16}; w2->widths[1] = {0, 0, 0}; w2->widths[2] = {0, 15, 15};
        w1->next = w2; w2->next = nullptr;
        info->cwdh = w1;
        b.Seal();
        res.resource = b.data;
        res.font_info = info;
    }
};
} // namespace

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
    CHECK(std::fabs(m.Advance(U'あ', 9) - 9.0f) < 1e-4f);   // 16 × 9/16
    CHECK(std::fabs(m.Advance(U'B', 16) - 10.0f) < 1e-4f);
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
