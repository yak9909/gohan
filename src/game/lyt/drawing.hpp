#pragma once
#include "core/limits.hpp"
#include <cstddef>
#include <cstdint>

namespace gohan::game::lyt {
// プラグイン独自の描画指示。ゲームのオブジェクトの配置を表す型ではない。
enum class Screen : unsigned { Top, Bottom };
// Game はゲームが読み込み済みの通常の書体を借りる。Game の時だけ Command::scale は 16 分の 1 単位
// （9 なら 0.5625 倍）。Main・Numeric の scale は整数倍。
enum class Font : unsigned { Main, Numeric, Game };
inline constexpr unsigned GameFontScaleUnit = 16;
enum class Kind : unsigned { Rectangle, Text, Image, Repeat };
enum class Texture : unsigned { Ui, DashHorizontal, DashVertical, TitleAlpha, TitleLuminance, TitleWindow, TitleSelection, TitleSelectionBack, TitleSelection2, TitleSelection3, TitleSelection4, TitleSelection5, TitleSelection6, TitleSelection7, TitleSelection8, TitleSelection9, Count };
static_assert(static_cast<unsigned>(Texture::Count) - static_cast<unsigned>(Texture::TitleSelection) ==
              core::limits::RendererSelectionSurfaces);
struct Rect {
    int x = 0, y = 0, width = 0, height = 0;
};
struct Command {
    Kind kind = Kind::Rectangle;
    Rect bounds{};
    Rect clip{};
    std::uint32_t color = 0;
    Font font = Font::Main;
    unsigned scale = 0;
    unsigned slot = 0;
    unsigned length = 0;
    // 画像は source の範囲を整数倍で描く。分割の中央だけは伸ばす。
    // Repeat の source.x/y は繰り返しの位相（元画像の画素）。
    Rect source{};
    Texture texture = Texture::Ui;
    char16_t text[core::limits::RendererChars + 1]{};
};
struct ScreenDrawing {
    Command commands[core::limits::RendererCommands]{};
    std::size_t count = 0;
    std::size_t rectangles = 0;
    std::size_t texts = 0;
    std::size_t characters = 0;
    std::size_t estimatedBytes = 0;
    std::size_t pictureLimit = core::limits::RendererRects;
};
// 上・下の画面は別々に確定される。revisions は確定が入れ替わるたびに増え、
// ゲーム側は変化のあった画面だけを組み直す。
struct Drawing {
    ScreenDrawing screens[2]{};
    std::uint32_t revisions[2]{};
};
// 字形のアトラス（1 枚の A4 画像）と、その字形表。マップは (文字コード, 字形番号) の組を
// 文字コードの昇順に並べた物。widths は字形ごとの 3 バイト（左, 字形幅, 送り幅）。
enum class TextureFormat { Rgba8, L4 };
struct TextureResource {
    const std::uint8_t *data = nullptr;
    std::size_t bytes = 0;
    unsigned width = 0, height = 0;
    TextureFormat format = TextureFormat::Rgba8;
    // 輝度の黒→白の色（0xAARRGGBB）。不透明度は画像に含めず Pane に渡す。
    std::uint32_t black = 0, white = 0xFFFFFFFFu;
    unsigned opacity = 255;
    // PCの部品プレビューだけで使う元画像等は、ゲームのヒープへ複製しない。
    bool gpuResident = true;
};
struct FontResource {
    const std::uint8_t *atlas = nullptr;
    std::size_t atlasBytes = 0;
    const std::uint8_t *widths = nullptr;
    std::size_t glyphs = 0;
    const std::uint16_t *mainMap = nullptr;
    std::size_t mainCount = 0;
    const std::uint16_t *numericMap = nullptr;
    std::size_t numericCount = 0;
    // アトラスの寸法。字形は 1 画素の隙間を空けた格子に並び、塗りつぶし用のセルが 1 つある。
    unsigned sheetWidth = 0, sheetHeight = 0;
    unsigned cellWidth = 0, cellHeight = 0, columns = 0;
    unsigned solidGlyph = 0;
    // UI・窓・帯の全画像。導入時に一括で常駐させる。
    const TextureResource *textures = nullptr;
    std::size_t textureCount = 0;
};
enum class BackgroundResult { NotAttempted, Ready, HeapUnavailable, InsufficientSpace, AllocateFailed, FlushFailed, BlockTooSmall, BudgetExceeded };
struct BackgroundAllocation {
    BackgroundResult result = BackgroundResult::NotAttempted;
    unsigned freeBytes = 0, largestBlock = 0;
    bool measured = false;
};
struct HeapMeasurement {
    unsigned freeBytes = 0, largestBlock = 0;
    bool measured = false;
};
struct RendererMemory {
    HeapMeasurement before, after, current;
    unsigned gameBytes = 0, gameUpperBytes = 0, pluginBytes = 0, commandBytes = 0;
    unsigned fontBytes = 0, uiBytes = 0, windowBytes = 0, selectionBytes = 0;
    BackgroundAllocation background;
    unsigned iconCacheBytes = 0;
};
// 全画像の開始を GPU 用の 128 バイト境界に揃える。一つの確保の先頭から数える。
inline std::size_t TextureOffset(const FontResource &font, std::size_t index) {
    std::size_t bytes = (font.atlasBytes + 127) / 128 * 128;
    for (std::size_t i = 0; i < index; ++i)
        if (font.textures[i].gpuResident) bytes += (font.textures[i].bytes + 127) / 128 * 128;
    return bytes;
}
} // namespace gohan::game::lyt
