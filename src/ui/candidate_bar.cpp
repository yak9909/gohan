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
// 全選択は候補欄の右、左右は右上。文字の色は空白のキーと同じ。
struct KeyShape { Key key; const char *label; unsigned scale; };
constexpr KeyShape KeyShapes[] = {{Key::SelectAll, "全選択", TextScale},
                                  {Key::Left, "←", game::lyt::GameFontScaleUnit * 4 / 5},
                                  {Key::Right, "→", game::lyt::GameFontScaleUnit * 4 / 5}};
constexpr renderer::Rect ArrowGround{277, 1, 42, 21};
constexpr std::uint32_t KeyTop = 0xFFD28A46u, KeyBottom = 0xFF965F2Du, KeyInk = 0xFF3C1400u;
constexpr std::uint32_t PressedTop = 0xFFFFB181u, PressedBottom = 0xFFFFE8C3u, PressedInk = 0xFFB85E3Au;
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
// 角の画素を背面の色で隠し、ゲームのキーと同じ丸みにする。strong は消去のキーの角、弱い方は角の 1 画素だけ。
void Round(renderer::Canvas &canvas, int x, int y, int right, int down, bool strong) {
    const auto dot = [&](int dx, int dy, std::uint32_t alpha) {
        canvas.FillRect({x + dx * right, y + dy * down, 1, 1}, (Panel << 8 >> 8) | alpha << 24);
    };
    if (!strong) { dot(0, 0, 0x80); return; }
    dot(0, 0, 0xFF); dot(1, 0, 0x45); dot(0, 1, 0x45); dot(0, 2, 0x21);
}
void DrawKeys(renderer::Canvas &canvas) {
    game::GameFontMetrics font;
    const bool letters = font.Bind(game::LoadedUiFont());
    auto ground = ArrowGround;
    ground.y += current.shift;
    canvas.FillRect(ground, Panel);
    for (const auto &shape : KeyShapes) {
        const auto place = KeyPlace(shape.key);
        const renderer::Rect box{place.x, place.y + current.shift, place.width, place.height};
        const bool on = current.pressed == shape.key;
        if (current.pictures) canvas.KeyPicture(box, on, on ? PressedTop : KeyTop, on ? PressedBottom : KeyBottom);
        else canvas.FillRect(box, on ? PressedBottom : KeyTop); // 絵を写し終えるまでの短い間
        const int right = box.x + box.width - 1, bottom = box.y + box.height - 1;
        if (shape.key != Key::Right) {
            const bool strong = shape.key == Key::Left;
            Round(canvas, box.x, box.y, 1, 1, strong);
            Round(canvas, box.x, bottom, 1, -1, strong);
        }
        if (shape.key != Key::Left) {
            Round(canvas, right, box.y, -1, 1, true);
            Round(canvas, right, bottom, -1, -1, true);
        }
        if (!letters) continue;
        const char *label = shape.key == Key::SelectAll && current.all_selected ? "解除" : shape.label;
        char16_t text[4];
        const auto length = core::ToUtf16(label, text, std::size(text)).written;
        float width = 0;
        for (std::size_t i = 0; i < length; ++i) width += font.Advance(text[i], shape.scale);
        const float height = float(font.Height()) * float(shape.scale) / float(game::lyt::GameFontScaleUnit);
        canvas.Text(box.x + int((float(box.width) - width) * 0.5f + 0.5f) + on,
                    box.y + int((float(box.height) - height) * 0.5f + 0.5f) + on, label, on ? PressedInk : KeyInk, shape.scale,
                    renderer::Font::Game);
    }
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
    DrawKeys(canvas);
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
