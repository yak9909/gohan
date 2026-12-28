#include "ui/feet_label.hpp"
#include "core/utf.hpp"
#include "core/signal.hpp"
#include <algorithm>
#include <array>

namespace gohan::ui::feet_label {
namespace {
constexpr unsigned Chars = core::limits::RendererChars;
std::array<char, 3 * Chars + 1> text{};
std::uint32_t revision = 0;
core::Signal stopped;
constexpr unsigned Scale = game::lyt::GameFontScaleUnit * 9 / 16;
constexpr unsigned MinScale = game::lyt::GameFontScaleUnit * 9 / 20;
// 通知は右から入退場するので、最も左へ来る位置の手前に収めれば常に読める。
constexpr int Left = 6, Bottom = 234, Pad = 4;
constexpr int Right = 400 + core::design::ca2::Notice::Right - core::design::ca2::Notice::Width - 6;
static_assert(Right > Left + 2 * Pad);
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
bool Paint(renderer::Canvas &canvas, int right_limit) {
    if (!Visible()) return true;
    if (!canvas.Began() || canvas.CurrentScreen() != renderer::Screen::Top) return false;
    if (right_limit <= Left + 2 * Pad) return false;
    const int available = std::min(Right, right_limit) - Left - 2 * Pad;
    const auto font = renderer::Font::Game;
    std::string_view line{text.data()};
    unsigned scale = Scale;
    int width = renderer::MeasureText(line, scale, font);
    if (width <= 0) return false;
    // 長い名前はまず縮める。読める大きさの下限より小さくはせず、収まる分を残す。
    if (width > available) {
        scale = std::max(MinScale, Scale * static_cast<unsigned>(available) / static_cast<unsigned>(width));
        width = renderer::MeasureText(line, scale, font);
    }
    const int height = renderer::TextHeight(scale, font);
    if (!height) return false;
    while (width > available && !line.empty()) {
        // 収まらない時は UTF-8 の字の境目まで短くする。
        std::size_t n = line.size() - 1;
        while (n && (static_cast<unsigned char>(line[n]) & 0xC0u) == 0x80u) --n;
        line = line.substr(0, n);
        width = renderer::MeasureText(line, scale, font);
    }
    if (width <= 0) return false;
    const int x = Left, y = Bottom - height - 2 * Pad;
    if (canvas.FillRect({x, y, width + 2 * Pad, height + 2 * Pad}, 0xC0202020u) != renderer::Result::Added)
        return false;
    return canvas.Text(x + Pad, y + Pad, line, 0xFFFFFFFFu, scale, font) == renderer::Result::Added;
}
}
