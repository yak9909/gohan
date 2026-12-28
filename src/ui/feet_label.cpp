#include "ui/feet_label.hpp"
#include "core/utf.hpp"
#include "core/signal.hpp"
#include <algorithm>
#include <array>

namespace gohan::ui::feet_label {
namespace {
constexpr unsigned Chars = core::limits::RendererChars;
std::array<char, 3 * Chars + 1> text{};
std::uint16_t id = 0, flags = 0;
bool visible = false;
std::uint32_t revision = 0;
core::Signal stopped;
constexpr unsigned Scale = game::lyt::GameFontScaleUnit * 9 / 16;
constexpr unsigned MinScale = game::lyt::GameFontScaleUnit * 9 / 20;
// 通知は右から入退場するので、最も左へ来る位置の手前に収めれば常に読める。
constexpr int Left = 6, Bottom = 234, Pad = 4;
constexpr int Right = 400 + core::design::ca2::Notice::Right - core::design::ca2::Notice::Width - 6;
static_assert(Right > Left + 2 * Pad);

void Hex4(std::uint16_t value, char *out) {
    constexpr char digits[] = "0123456789ABCDEF";
    for (unsigned i = 0; i < 4; ++i)
        out[i] = digits[(value >> (12 - 4 * i)) & 0xFu];
}
}
void Set(bool show, std::uint16_t item_id, std::uint16_t item_flags, std::string_view value) {
    if (stopped.Get()) return;
    if (!show) {
        if (visible) ++revision;
        visible = false;
        return;
    }
    std::array<char, text.size()> next{};
    if (!value.empty()) {
        // 名称の先頭に番号との区切りを入れ、1命令の最大字数内に納める。
        char16_t wide[Chars]{};
        const auto converted = core::ToUtf16(value, wide, Chars);
        if (converted.written) {
            next[0] = ' ';
            core::ToUtf8({wide, converted.written}, next.data() + 1, next.size() - 1);
        }
    }
    if (visible && id == item_id && flags == item_flags && text == next) return;
    visible = true;
    id = item_id;
    flags = item_flags;
    text = next;
    ++revision;
}
void Stop() { stopped.Set(); }
bool Visible() { return !stopped.Get() && visible; }
std::uint32_t Revision() { return revision; }
bool Paint(renderer::Canvas &canvas, int right_limit) {
    if (!Visible()) return true;
    if (!canvas.Began() || canvas.CurrentScreen() != renderer::Screen::Top) return false;
    if (right_limit <= Left + 2 * Pad) return false;
    const int available = std::min(Right, right_limit) - Left - 2 * Pad;
    const auto font = renderer::Font::Game;
    char flag_text[6] = {'(', 0, 0, 0, 0, ')'};
    char id_text[4];
    Hex4(flags, flag_text + 1);
    Hex4(id, id_text);
    const std::string_view flag_line{flag_text, flags ? sizeof(flag_text) : 0};
    const std::string_view id_line{id_text, sizeof(id_text)};
    std::string_view name_line{text.data()};
    unsigned scale = Scale;
    int flag_width = 0, id_width = 0, name_width = 0;
    const auto measure = [&] {
        flag_width = renderer::MeasureText(flag_line, scale, font);
        id_width = renderer::MeasureText(id_line, scale, font);
        name_width = renderer::MeasureText(name_line, scale, font);
        return flag_width + id_width + name_width;
    };
    int width = measure();
    if (id_width <= 0 || (flags && flag_width <= 0)) return false;
    // まず全部を縮める。各色は別命令なので、切り上げた送り幅を足して位置を決める。
    if (width > available) {
        scale = std::max(MinScale, Scale * static_cast<unsigned>(available) / static_cast<unsigned>(width));
        width = measure();
    }
    if (flag_width + id_width > available) return false; // 番号だけは途中で切らない
    const int height = renderer::TextHeight(scale, font);
    if (!height) return false;
    while (width > available && !name_line.empty()) {
        // 収まらない時も番号を残し、名称だけを UTF-8 の字の境目まで短くする。
        std::size_t n = name_line.size() - 1;
        while (n && (static_cast<unsigned char>(name_line[n]) & 0xC0u) == 0x80u) --n;
        name_line = name_line.substr(0, n > 1 ? n : 0);
        name_width = renderer::MeasureText(name_line, scale, font);
        width = flag_width + id_width + name_width;
    }
    const int x = Left, y = Bottom - height - 2 * Pad;
    if (canvas.FillRect({x, y, width + 2 * Pad, height + 2 * Pad}, 0xC0202020u) != renderer::Result::Added)
        return false;
    const int start = x + Pad, top = y + Pad;
    if (flags && canvas.Text(start, top, flag_line, 0xFFFFC060u, scale, font) != renderer::Result::Added)
        return false;
    if (canvas.Text(start + flag_width, top, id_line, 0xFF80D8FFu, scale, font) != renderer::Result::Added)
        return false;
    return name_line.empty() ||
        canvas.Text(start + flag_width + id_width, top, name_line, 0xFFFFFFFFu, scale, font) == renderer::Result::Added;
}
}
