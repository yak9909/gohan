#pragma once
#include "core/limits.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace gohan::game::lyt {
// プラグイン独自の描画指示。ゲームのオブジェクトの配置を表す型ではない。
enum class Screen : unsigned { Top, Bottom };
// Game はゲームが読み込み済みの通常の書体を借りる。Game の時だけ Command::scale は 400 分の 1 単位
// （225 なら 0.5625 倍、288 なら 0.72 倍）。Main・Numeric の scale は整数倍。
enum class Font : std::uint8_t { Main, Numeric, Game };
inline constexpr unsigned GameFontScaleUnit = 400;
enum class Kind : std::uint8_t { Rectangle, Text, Image, Repeat, Key };
enum class Texture : std::uint8_t { Ui, DashHorizontal, DashVertical, TitleAlpha, TitleLuminance, TitleWindow, TitleSelection, TitleSelectionBack, TitleSelection2, TitleSelection3, TitleSelection4, TitleSelection5, TitleSelection6, TitleSelection7, TitleSelection8, TitleSelection9, Count };
static_assert(static_cast<unsigned>(Texture::Count) - static_cast<unsigned>(Texture::TitleSelection) ==
              core::limits::RendererSelectionSurfaces);
struct Rect {
    int x = 0, y = 0, width = 0, height = 0;
};
// 描画指示の中の範囲。画素の整数を 16 ビットで持つ（細かさは Rect と同じ 1 画素、範囲だけ ±32767）。
// 収まらない範囲は描く側（Canvas）が受け付けない（FitsBox）。
struct Box {
    std::int16_t x = 0, y = 0, width = 0, height = 0;
    constexpr Box() = default;
    constexpr Box(int x_, int y_, int width_, int height_)
        : x(static_cast<std::int16_t>(x_)), y(static_cast<std::int16_t>(y_)),
          width(static_cast<std::int16_t>(width_)), height(static_cast<std::int16_t>(height_)) {}
    constexpr Box(const Rect &r) : Box(r.x, r.y, r.width, r.height) {}
    constexpr operator Rect() const { return {x, y, width, height}; }
};
constexpr bool FitsBox(const Rect &r) {
    constexpr int low = std::numeric_limits<std::int16_t>::min(), high = std::numeric_limits<std::int16_t>::max();
    return r.x >= low && r.x <= high && r.y >= low && r.y <= high && r.width >= low && r.width <= high &&
           r.height >= low && r.height <= high;
}
// 1 つの描画指示（36 バイト）。文字は画面の器の文字の表に、slot の枠として持つ。
struct Command {
    Box bounds{};
    Box clip{};
    // 画像は source の範囲を整数倍で描く。分割の中央だけは伸ばす。
    // Key はゲームのキーの絵を bounds に伸ばす（切り抜きは効かない）。color が上、source.x/y が下の頂点色、scale が 1 なら押下。
    // Repeat の source.x/y は繰り返しの位相（元画像の画素）。
    Box source{};
    std::uint32_t color = 0;
    Kind kind = Kind::Rectangle;
    Font font = Font::Main;
    Texture texture = Texture::Ui;
    std::uint16_t scale = 0;
    std::uint8_t slot = 0;
    std::uint8_t length = 0;
};
static_assert(sizeof(Command) == 36);
static_assert(core::limits::RendererTexts <= 0xF0 && core::limits::RendererChars <= 0xFF);
// 文字の表の中の、枠ごとの先頭（枠の字数を詰めて並べる）。
inline constexpr auto TextOffsets = [] {
    std::array<std::uint16_t, core::limits::RendererTexts + 1> offsets{};
    for (std::size_t i = 0; i < core::limits::RendererTexts; ++i)
        offsets[i + 1] = static_cast<std::uint16_t>(offsets[i] + core::limits::RendererSlotChars[i]);
    return offsets;
}();
inline constexpr std::size_t TextChars = TextOffsets[core::limits::RendererTexts];
// 1 画面の器の見出しと文字の表。命令の並びは BasicScreenDrawing が持つ。
// 初期値は全部 0（.bss に置く）。pictureLimit は Canvas::Begin が画面に合わせて決める。
struct ScreenHeader {
    std::size_t count = 0;
    std::size_t rectangles = 0;
    std::size_t texts = 0;
    std::size_t characters = 0;
    std::size_t estimatedBytes = 0;
    std::size_t pictureLimit = 0;
    char16_t text[TextChars]{};
    char16_t *Text(unsigned slot) { return text + TextOffsets[slot]; }
    // 文字の指示の枠の字。枠が無効なら nullptr。
    const char16_t *Text(const Command &command) const {
        return command.slot < core::limits::RendererTexts ? text + TextOffsets[command.slot] : nullptr;
    }
};
template <std::size_t Capacity> struct BasicScreenDrawing : ScreenHeader {
    static constexpr std::size_t capacity = Capacity;
    Command commands[Capacity]{};
};
inline constexpr std::size_t TopCommands = core::limits::RendererCommands;
inline constexpr std::size_t BottomCommands = core::limits::RendererBottomRects + core::limits::RendererTexts;
using TopScreenDrawing = BasicScreenDrawing<TopCommands>;
using BottomScreenDrawing = BasicScreenDrawing<BottomCommands>;
using ScreenDrawing = TopScreenDrawing;
// 大きさの違う器を同じ形で読む。
struct ScreenView {
    const ScreenHeader &header;
    const Command *commands;
    std::size_t capacity;
    template <std::size_t N>
    ScreenView(const BasicScreenDrawing<N> &drawing) : header(drawing), commands(drawing.commands), capacity(N) {}
    ScreenView(const ScreenHeader &header_, const Command *commands_, std::size_t capacity_)
        : header(header_), commands(commands_), capacity(capacity_) {}
    std::size_t Count() const { return header.count < capacity ? header.count : capacity; }
};
// 上・下の画面は別々に確定される。revisions は確定が入れ替わるたびに増え、
// ゲーム側は変化のあった画面だけを組み直す。
struct Drawing {
    TopScreenDrawing top{};
    BottomScreenDrawing bottom{};
    std::uint32_t revisions[2]{};
    ScreenView View(Screen screen) const {
        if (screen == Screen::Bottom) return bottom;
        return top;
    }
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
