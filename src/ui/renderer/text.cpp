#include "ui/renderer/internal.hpp"
#include "core/utf.hpp"
#include "game/game_font.hpp"
#include "core/signal.hpp"
#include <iterator>

namespace gohan::ui::renderer {
using game::lyt::GameFontScaleUnit;
namespace {
// Main の字はゲームの書体（等倍で 0.5625 倍）で描く（2026-12-10 利用者の決定。美咲ゴシックは廃止）。
// 製品では書体を借りられない間（読み込み前など）は描かない。数字（Font::Numeric）は自前の書体のまま。
// PC のプレビューと試験はゲームの書体を借りられないので、代役のアトラスの美咲で描く。
constexpr unsigned MainScale = 9 * GameFontScaleUnit / 16; // 0.5625 倍

struct Line {
    char16_t text[core::limits::RendererChars + 1]{};
    std::size_t length = 0;
    int width = 0;
    bool valid = true;
    bool truncated = false;
};
Line Prepare(std::string_view text, Font font) {
    Line line;
    char16_t decoded[core::limits::RendererChars + 1];
    const auto result = core::ToUtf16(text, decoded, std::size(decoded));
    line.valid = result.valid;
    line.truncated = result.truncated;
    for (std::size_t i = 0; i < result.written; ++i) {
        const auto advance = detail::Advance(decoded[i], font);
        if (!advance)
            continue;
        line.text[line.length++] = decoded[i];
        line.width += advance;
    }
    return line;
}
// ゲームの書体: 字は全部残す（表に無い字はゲームと同じく代わりの字形で描かれ、幅もその字形の幅）。
Line PrepareGame(std::string_view text, const game::GameFontMetrics &metrics, unsigned scale) {
    Line line;
    const auto result = core::ToUtf16(text, line.text, std::size(line.text));
    line.valid = result.valid;
    line.truncated = result.truncated;
    line.length = result.written;
    line.width = game::GameTextWidth(metrics, line.text, line.length, scale);
    return line;
}
bool ValidGameScale(unsigned scale) { return scale >= 1 && scale <= 4 * GameFontScaleUnit; }
// Main をゲームの書体に替える（倍率 n は 0.5625×n）。戻り値は Main から替えたか。
// 製品では書体を借りられなくても替える（Bound でないので描かず、幅は 0）。
bool Resolve(Font &font, unsigned &scale, game::GameFontMetrics &metrics) {
    if (font == Font::Main && scale >= 1 && scale <= 4) {
        const bool bound = metrics.Bind(game::LoadedUiFont());
#ifndef __3DS__
        if (!bound)
            return false; // PC の代役（美咲）で描く
#endif
        (void)bound;
        font = Font::Game;
        scale *= MainScale;
        return true;
    }
    if (font == Font::Game)
        metrics.Bind(game::LoadedUiFont());
    return false;
}
} // namespace

int MeasureText(std::string_view text, unsigned scale, Font font) {
    game::GameFontMetrics metrics;
    Resolve(font, scale, metrics);
    if (font == Font::Game) {
        if (!ValidGameScale(scale) || !metrics.Bound())
            return 0;
        return PrepareGame(text, metrics, scale).width;
    }
    if (scale < 1 || scale > 8 || (font != Font::Main && font != Font::Numeric))
        return 0;
    char16_t decoded[core::limits::RendererChars + 1];
    const auto result = core::ToUtf16(text, decoded, std::size(decoded));
    int width = 0;
    for (std::size_t i = 0; i < result.written; ++i) width += detail::Advance(decoded[i], font);
    return width * static_cast<int>(scale);
}

int TextHeight(unsigned scale, Font font) {
    game::GameFontMetrics metrics;
    Resolve(font, scale, metrics);
    if (font == Font::Game)
        return metrics.Bound() ? (metrics.LineFeed() * static_cast<int>(scale) + GameFontScaleUnit - 1) /
                                     static_cast<int>(GameFontScaleUnit)
                               : 0;
    return 8 * static_cast<int>(scale);
}

Result Canvas::Text(int x, int y, std::string_view text, std::uint32_t color,
                    unsigned scale, Font font) {
    game::GameFontMetrics metrics;
    const unsigned rowScale = scale;
    const bool converted = Resolve(font, scale, metrics);
    Line line;
    int height = 0;
    if (font == Font::Game) {
        if (converted && !metrics.Bound())
            return Result::Empty; // 書体を借りられるまで描かない
        if (!ValidGameScale(scale) || !metrics.Bound())
            return Result::Invalid;
        line = PrepareGame(text, metrics, scale);
        height = (metrics.LineFeed() * static_cast<int>(scale) + GameFontScaleUnit - 1) /
                 static_cast<int>(GameFontScaleUnit);
        if (converted)
            y -= (height - 8 * static_cast<int>(rowScale)) / 2; // 配置の値が前提にする 8 画素×倍率の行の真ん中に揃える
    } else {
        if (scale < 1 || scale > 8 || (font != Font::Main && font != Font::Numeric))
            return Result::Invalid;
        line = Prepare(text, font);
        height = 8 * static_cast<int>(scale);
    }
    if (!line.valid)
        return Result::Invalid;
    if (!line.length || !(color >> 24))
        return Result::Empty;
    const Rect bounds{x, y, font == Font::Game ? line.width : line.width * static_cast<int>(scale), height};
    if (!detail::Intersect(bounds, clip_).width)
        return Result::Empty;
    const auto result = Reserve(true, line.length);
    if (result != Result::Added)
        return result;
    if (!game::lyt::FitsBox(bounds) || !game::lyt::FitsBox(clip_))
        return Result::Invalid;
    const int slot = FindSlot(line.length);
    if (slot < 0)
        return Result::Full;
    auto &command = *Next();
    command = {};
    command.kind = game::lyt::Kind::Text;
    command.bounds = bounds;
    command.clip = clip_;
    command.font = font;
    command.scale = static_cast<std::uint16_t>(scale);
    command.color = color;
    command.slot = static_cast<std::uint8_t>(slot);
    command.length = static_cast<std::uint8_t>(line.length);
    // 枠の字数は line.length 以上（FindSlot）。終わりの 0 は持たない（読む側が length で数える）。
    char16_t *stored = header_->Text(command.slot);
    for (std::size_t i = 0; i < line.length; ++i)
        stored[i] = line.text[i];
    Account(true, line.length);
    return line.truncated ? Result::Truncated : Result::Added;
}
} // namespace gohan::ui::renderer
