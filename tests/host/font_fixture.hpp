#pragma once
// ゲームの書体の資源を、1 つの領域の中に組み立てる。
#include "game/game_font.hpp"
#include <cstdint>
#include <cstring>

namespace font_fixture {
using namespace gohan::game::generated;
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
} // namespace font_fixture
