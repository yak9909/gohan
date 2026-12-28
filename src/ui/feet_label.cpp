#include "ui/feet_label.hpp"
#include "core/utf.hpp"
#include "core/signal.hpp"
#include <array>

namespace gohan::ui::feet_label {
namespace {
constexpr unsigned Chars = core::limits::RendererChars;
std::array<char, 3 * Chars + 1> text{};
std::uint32_t revision = 0;
core::Signal stopped;
constexpr unsigned Scale = game::lyt::GameFontScaleUnit * 9 / 16;
}
void Set(std::string_view value) {
    if (stopped.Get()) return;
    char16_t wide[Chars + 1]{};
    const auto converted = core::ToUtf16(value, wide, Chars + 1);
    std::array<char, text.size()> next{};
    core::ToUtf8({wide, converted.written}, next.data(), next.size());
    if (text == next) return;
    text = next;
    ++revision;
}
void Stop() { stopped.Set(); }
bool Visible() { return !stopped.Get() && text[0] != '\0'; }
std::uint32_t Revision() { return revision; }
bool Paint(renderer::Canvas &canvas) {
    if (!Visible()) return true;
    if (!canvas.Began() || canvas.CurrentScreen() != renderer::Screen::Top) return false;
    constexpr int Right = 394, Bottom = 234, Pad = 4, Available = Right - 6 - 2 * Pad;
    const auto font = renderer::Font::Game;
    const int height = renderer::TextHeight(Scale, font);
    if (!height) return false;
    std::string_view line{text.data()};
    int width = renderer::MeasureText(line, Scale, font);
    while (width > Available && !line.empty()) {
        // 収まらない時は UTF-8 の字の境目まで短くする。
        std::size_t n = line.size() - 1;
        while (n && (static_cast<unsigned char>(line[n]) & 0xC0u) == 0x80u) --n;
        line = line.substr(0, n);
        width = renderer::MeasureText(line, Scale, font);
    }
    if (width <= 0) return false;
    const int x = Right - width - 2 * Pad, y = Bottom - height - 2 * Pad;
    if (canvas.FillRect({x, y, width + 2 * Pad, height + 2 * Pad}, 0xC0202020u) != renderer::Result::Added)
        return false;
    return canvas.Text(x + Pad, y + Pad, line, 0xFFFFFFFFu, Scale, font) == renderer::Result::Added;
}
}
