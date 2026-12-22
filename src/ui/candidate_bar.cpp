#include "ui/candidate_bar.hpp"
#include "core/utf.hpp"
#include "game/game_font.hpp"
#include <algorithm>

namespace gohan::ui::candidate_bar {
namespace {
// 行はキーボードの幅いっぱい。候補はその左の 278 画素に並べる。
constexpr int RowX = 1, RowY = 49, RowWidth = 318, RowHeight = 19, BarRight = 278;
constexpr int TextY = 50, Pad = 4;
// 色はキーボードの背面と、その上の明るい文字に合わせた設計値。
constexpr std::uint32_t Panel = 0xFF522810u, Edge = 0xFF3A1D0Cu, Light = 0xFFEFFFD6u;
constexpr std::uint32_t Ink = 0xFFFFF3D6u, BusyInk = 0x80FFF3D6u, Hint = 0x9EFFF3D6u;
constexpr float LightAlpha = 61, PulseAlpha = 100;
View current;
bool shown = false;

// 1 本の文字の枠より長い候補は、見えている字だけを枠ごとに分けて描く。
void DrawText(renderer::Canvas &canvas, const game::GameFontMetrics &font, float x, int y, std::u16string_view text) {
    std::size_t i = 0;
    while (i < text.size() && x < float(BarRight)) {
        const float advance = font.Advance(text[i], TextScale);
        if (x + advance <= float(RowX + 1)) { x += advance; ++i; continue; }
        std::size_t count = 0;
        float end = x;
        while (i + count < text.size() && count < core::limits::RendererChars && end < float(BarRight))
            end += font.Advance(text[i + count++], TextScale);
        char utf8[core::limits::RendererChars * 3 + 1];
        core::ToUtf8(text.substr(i, count), utf8, sizeof(utf8));
        canvas.Text(int(x + 0.5f), y, utf8, Ink, TextScale, renderer::Font::Game);
        x = end;
        i += count;
    }
}
void DrawCells(renderer::Canvas &canvas, int top) {
    game::GameFontMetrics font;
    if (!font.Bind(game::LoadedUiFont())) return;
    if (current.busy) {
        canvas.Text(RowX + 1 + Pad, top + TextY - RowY, "変換中", BusyInk, TextScale, renderer::Font::Game);
        return;
    }
    for (const auto &cell : current.cells) {
        if (cell.light > 0) {
            const int left = int(std::max(cell.x, float(RowX + 1)) + 0.5f);
            const int right = int(std::min(cell.x + cell.width, float(BarRight)) + 0.5f);
            const auto alpha = std::uint32_t(LightAlpha + PulseAlpha * std::clamp(cell.light - 1, 0.0f, 1.0f));
            if (right > left) canvas.FillRect({left, top + 1, right - left, RowHeight - 2}, (Light << 8 >> 8) | alpha << 24);
        }
        DrawText(canvas, font, cell.x + Pad, top + TextY - RowY, cell.text);
    }
    if (current.more_left) canvas.FillRect({RowX + 2, top + 3, 2, RowHeight - 6}, Hint);
    if (current.more_right) canvas.FillRect({BarRight - 3, top + 3, 2, RowHeight - 6}, Hint);
}
} // namespace

void Show(const View &view) { current = view; shown = true; }
void Hide() { current = {}; shown = false; }
bool Visible() { return shown; }
void Draw(renderer::Canvas &canvas) {
    if (!shown) return;
    const int top = RowY + current.shift;
    if (current.panel) {
        canvas.FillRect({RowX, top, RowWidth, RowHeight}, Panel);
        canvas.FrameRect({RowX, top, RowWidth, RowHeight}, Edge);
    }
    if (!canvas.BeginClip({RowX + 1, top + 1, BarRight - RowX - 1, RowHeight - 2})) return;
    DrawCells(canvas, top);
    canvas.EndClip();
}
float TextWidth(std::u16string_view text) {
    game::GameFontMetrics font;
    if (!font.Bind(game::LoadedUiFont())) return 0;
    float width = 0;
    for (const char16_t ch : text) width += font.Advance(ch, TextScale);
    return width;
}
bool Drawable(std::u16string_view text) {
    game::GameFontMetrics font;
    return !text.empty() && font.Bind(game::LoadedUiFont()) &&
           std::all_of(text.begin(), text.end(), [&](char16_t ch) { return ch >= 0x20 && ch != 0x7F && font.Drawable(ch); });
}
} // namespace gohan::ui::candidate_bar
