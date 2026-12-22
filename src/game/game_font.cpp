#include "game/game_font.hpp"
#include "game/lyt/drawing.hpp"
#include <cstring>

namespace gohan::game {
using namespace generated;
namespace {
constexpr std::uint32_t CfnuMagic = 0x554E4643u; // "CFNU"（読み込み後の書体の資源）
constexpr unsigned MaxChain = 128;                // CMAP・CWDH の連結をたどる上限

std::uint32_t ReadU32(const void *p) {
    std::uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
} // namespace

bool GameFontMetrics::Inside(const void *p, std::size_t bytes) const {
    const auto a = reinterpret_cast<std::uintptr_t>(p);
    return p && a >= begin_ && a <= end_ && bytes <= end_ - a;
}

bool GameFontMetrics::Bind(const NwFontResFont *font) {
    font_ = nullptr;
    info_ = nullptr;
    if (!font || !font->resource || !font->font_info)
        return false;
    const auto *resource = static_cast<const std::uint8_t *>(font->resource);
    if (ReadU32(resource) != CfnuMagic)
        return false;
    const std::uint32_t size = ReadU32(resource + 12);
    if (size < 32 || size > 0x800000u)
        return false;
    begin_ = reinterpret_cast<std::uintptr_t>(resource);
    end_ = begin_ + size;
    if (!Inside(font->font_info, sizeof(NwFontFinf)))
        return false;
    const auto *info = font->font_info;
    if (!info->height || !info->width || !info->line_feed)
        return false;
    info_ = info;
    font_ = font;
    return true;
}

int GameFontMetrics::Glyph(char32_t code, bool fallback) const {
    if (!info_ || code > 0xFFFF)
        return -1;
    const int alternate = info_->alternate_glyph;
    const NwFontCmap *map = info_->cmap;
    for (unsigned steps = 0; map && steps < MaxChain; ++steps) {
        if (!Inside(map, sizeof(NwFontCmap)))
            return -1;
        const unsigned begin = map->first_character, end = map->last_character;
        if (begin > end)
            return -1;
        if (code >= begin && code <= end) {
            unsigned glyph = 0xFFFF;
            const auto *data = reinterpret_cast<const std::uint8_t *>(map) + sizeof(NwFontCmap);
            if (map->method == 0) { // 連続: 先頭の字形番号 + 差
                if (!Inside(data, 2))
                    return -1;
                std::uint16_t first;
                std::memcpy(&first, data, 2);
                glyph = (first + (code - begin)) & 0xFFFFu;
            } else if (map->method == 1) { // 表: 字ごとの字形番号
                if (!Inside(data, 2 * (end - begin + 1)))
                    return -1;
                std::uint16_t g;
                std::memcpy(&g, data + 2 * (code - begin), 2);
                glyph = g;
            } else if (map->method == 2) { // 組の二分探索
                const auto *scan = reinterpret_cast<const NwFontCmapScanPrefix *>(map);
                if (!Inside(scan, sizeof(NwFontCmapScanPrefix)))
                    return -1;
                const unsigned count = scan->pair_count;
                if (!Inside(scan->pairs, sizeof(NwFontCmapScanPair) * count))
                    return -1;
                unsigned lo = 0, hi = count;
                while (lo < hi) {
                    const unsigned mid = lo + (hi - lo) / 2;
                    if (scan->pairs[mid].character < code)
                        lo = mid + 1;
                    else
                        hi = mid;
                }
                if (lo < count && scan->pairs[lo].character == code)
                    glyph = scan->pairs[lo].glyph;
            } else {
                return -1;
            }
            if (glyph != 0xFFFF)
                return static_cast<int>(glyph);
            return fallback ? alternate : -1;
        }
        map = map->next;
    }
    if (map)
        return -1; // 連結が長すぎる（壊れた表）
    return fallback ? alternate : -1;
}

bool GameFontMetrics::Drawable(char32_t code) const {
    if (!info_)
        return false;
    const int glyph = Glyph(code, false);
    return glyph >= 0 && glyph != info_->alternate_glyph;
}

int GameFontMetrics::RawAdvance(int glyph) const {
    if (!info_ || glyph < 0)
        return 0;
    int advance = info_->default_widths.char_width;
    const NwFontCwdh *widths = info_->cwdh;
    for (unsigned steps = 0; widths && steps < MaxChain; ++steps) {
        if (!Inside(widths, sizeof(NwFontCwdh)))
            return 0;
        const unsigned begin = widths->first_glyph, end = widths->last_glyph;
        if (begin > end)
            return 0;
        if (static_cast<unsigned>(glyph) >= begin && static_cast<unsigned>(glyph) <= end) {
            const auto *entry = &widths->widths[static_cast<unsigned>(glyph) - begin];
            if (!Inside(entry, sizeof(NwFontCharWidths)))
                return 0;
            advance = entry->char_width;
            break;
        }
        widths = widths->next;
    }
    return advance > 0 ? advance : 0;
}

float GameFontMetrics::Advance(char32_t code, unsigned scale) const {
    const int glyph = Glyph(code);
    return static_cast<float>(RawAdvance(glyph)) * static_cast<float>(scale) / static_cast<float>(lyt::GameFontScaleUnit);
}

int GameTextWidth(const GameFontMetrics &metrics, const char16_t *text, std::size_t length, unsigned scale) {
    if (!metrics.Bound())
        return 0;
    float width = 0; // 字ごとに切り捨てず、浮動小数で足してから切り上げる
    for (std::size_t i = 0; i < length; ++i) width += metrics.Advance(text[i], scale);
    const int whole = static_cast<int>(width);
    return width > static_cast<float>(whole) ? whole + 1 : whole;
}

int GameFontMetrics::LineFeed() const { return info_ ? info_->line_feed : 0; }
int GameFontMetrics::Height() const { return info_ ? info_->height : 0; }
int GameFontMetrics::Width() const { return info_ ? info_->width : 0; }

#ifdef __3DS__
const NwFontResFont *LoadedUiFont() {
    auto *manager = *reinterpret_cast<g_FontMgr_t *>(g_FontMgr_addr);
    if (!manager)
        return nullptr;
    return reinterpret_cast<Font_GetLoadedFont_t>(Font_GetLoadedFont_addr)(manager, 0);
}
#else
namespace {
const NwFontResFont *hostFont = nullptr;
}
// host の試験だけ: 借りる書体を差し替える。
void SetLoadedUiFontForHost(const NwFontResFont *font) { hostFont = font; }
const NwFontResFont *LoadedUiFont() { return hostFont; }
#endif
} // namespace gohan::game
