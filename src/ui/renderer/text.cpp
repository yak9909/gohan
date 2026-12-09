#include "ui/renderer/internal.hpp"
#include "core/utf.hpp"
#include "game/game_font.hpp"
#include "core/signal.hpp"
#include <iterator>

namespace gohan::ui::renderer {
using game::lyt::GameFontScaleUnit;
namespace {
// Main の字はゲームの書体（0.5625 倍）で描く（2026-12-09 利用者の決定。美咲はやめた）。
// 書体を借りられない時（読み込み前など）だけ美咲で描く。開発用の切り替えで美咲に戻せる。
core::Signal misakiForced;
constexpr unsigned PreviewScale16 = 9;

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
Line PrepareGame(std::string_view text, const game::GameFontMetrics &metrics, unsigned scale16) {
    Line line;
    const auto result = core::ToUtf16(text, line.text, std::size(line.text));
    line.valid = result.valid;
    line.truncated = result.truncated;
    line.length = result.written;
    line.width = game::GameTextWidth(metrics, line.text, line.length, scale16);
    return line;
}
bool ValidGameScale(unsigned scale16) { return scale16 >= 1 && scale16 <= 4 * GameFontScaleUnit; }
// 開発用の切り替えが入っていて書体を借りられる時だけ、Main の等倍をゲームの書体に替える。
// 戻り値は Main から替えたか。
bool Resolve(Font &font, unsigned &scale, game::GameFontMetrics &metrics) {
    if (font == Font::Main && scale == 1 && !misakiForced.Get() &&
        metrics.Bind(game::LoadedUiFont())) {
        font = Font::Game;
        scale = PreviewScale16;
        return true;
    }
    if (font == Font::Game)
        metrics.Bind(game::LoadedUiFont());
    return false;
}
} // namespace

void SetGameFontPreview(bool enabled) { misakiForced.Set(!enabled); }
bool GameFontPreview() { return !misakiForced.Get(); }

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
    const bool converted = Resolve(font, scale, metrics);
    Line line;
    int height = 0;
    if (font == Font::Game) {
        if (!ValidGameScale(scale) || !metrics.Bound())
            return Result::Invalid;
        line = PrepareGame(text, metrics, scale);
        height = (metrics.LineFeed() * static_cast<int>(scale) + GameFontScaleUnit - 1) /
                 static_cast<int>(GameFontScaleUnit);
        if (converted)
            y -= (height - 8) / 2; // 美咲の 8 画素の行の真ん中に揃える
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
    auto &current = Current();
    const auto result = detail::Reserve(current, true, line.length);
    if (result != Result::Added)
        return result;
    const int slot = detail::FindSlot(current, line.length);
    if (slot < 0)
        return Result::Full;
    auto &command = current.commands[current.count];
    command.kind = game::lyt::Kind::Text;
    command.bounds = bounds;
    command.clip = clip_;
    command.font = font;
    command.scale = scale;
    command.color = color;
    command.slot = static_cast<unsigned>(slot);
    command.length = static_cast<unsigned>(line.length);
    for (std::size_t i = 0; i <= line.length; ++i)
        command.text[i] = line.text[i];
    detail::Account(current, true, line.length);
    return line.truncated ? Result::Truncated : Result::Added;
}
} // namespace gohan::ui::renderer
