#include "ui/island_overlay.hpp"
#include "core/signal.hpp"
#include "core/utf.hpp"
#include <algorithm>
#include <array>
#include <string_view>

namespace gohan::ui::island_overlay {
namespace {
using namespace game::island_identity;
Snapshot shown{};
std::uint32_t revision = 0;
core::Signal stopped, hidden;
constexpr int Left = 6, Top = 6, Pad = 4, Gap = 2;
// 通知の左端と重ならない。足元名は左下にあり、最大5行だけのこの表示は左上。
constexpr int Right = 400 + core::design::ca2::Notice::Right - core::design::ca2::Notice::Width - 6;
constexpr unsigned Scale = game::lyt::GameFontScaleUnit * 9 / 16;
constexpr unsigned MinScale = game::lyt::GameFontScaleUnit * 9 / 20;
static_assert(Right > Left + 2 * Pad);
using Row = std::array<char, 38>;
Row PlayerRow(const Resident &value) {
    Row row{};
    if (!ValidPlayerId(value.id)) return row;
    const auto n = static_cast<std::size_t>(std::find(value.name.begin(), value.name.end(), char16_t(0)) - value.name.begin());
    if (!n || n == value.name.size()) return row;
    auto utf = core::ToUtf8({value.name.data(), n}, row.data(), row.size() - 9);
    if (!utf.valid || utf.truncated || !utf.written) return {};
    row[utf.written] = ' ';
    const auto id = HexId(value.id);
    std::copy(id.begin(), id.end(), row.begin() + utf.written + 1);
    return row;
}
Row SessionRow(std::uint32_t id) {
    Row row{};
    constexpr std::string_view prefix = "Session ";
    std::copy(prefix.begin(), prefix.end(), row.begin());
    const auto hex = HexId(id);
    std::copy(hex.begin(), hex.end(), row.begin() + prefix.size());
    return row;
}
}
void Set(const game::island_identity::Snapshot &value) {
    if (stopped.Get()) return;
    // 通信失効時の呼出しは完全な空欄とする。前の住人を保持しない。
    const auto next = value.session ? value : Snapshot{};
    // OFF直後の次フレームでも、確定した現在の状態を表示に反映する。
    hidden.Set(false);
    if (shown == next) return;
    shown = next;
    ++revision;
}
void Hide() { hidden.Set(); }
bool Visible() { return !stopped.Get() && !hidden.Get() && shown.session; }
std::uint32_t Revision() { return revision; }
void Stop() { stopped.Set(); }
bool Paint(renderer::Canvas &canvas) {
    if (!Visible()) return true;
    if (!canvas.Began() || canvas.CurrentScreen() != renderer::Screen::Top) return false;
    std::array<Row, 5> rows{};
    rows[0] = SessionRow(shown.session);
    unsigned count = 1;
    for (const auto &player : shown.players) {
        const auto row = PlayerRow(player);
        if (row[0]) rows[count++] = row;
    }
    const auto font = renderer::Font::Game;
    const int available = Right - Left - 2 * Pad;
    unsigned scale = Scale;
    int widest = 0;
    for (unsigned i = 0; i < count; ++i) widest = std::max(widest, renderer::MeasureText(rows[i].data(), scale, font));
    if (!widest) return false;
    if (widest > available) scale = std::max(MinScale, Scale * static_cast<unsigned>(available) / static_cast<unsigned>(widest));
    widest = 0;
    for (unsigned i = 0; i < count; ++i) {
        // 全IDは常に維持する。最小尺度でも長い場合は名前だけを符号の境目で縮める。
        auto &row = rows[i];
        int width = renderer::MeasureText(row.data(), scale, font);
        while (i && width > available) {
            std::string_view line(row.data());
            if (line.size() <= 8) break;
            const auto id = line.size() - 8;
            auto n = id - 1;
            if (!n) {
                std::move(row.begin() + id, row.begin() + line.size() + 1, row.begin());
            } else {
                --n;
                while (n && (static_cast<unsigned char>(row[n]) & 0xC0u) == 0x80u) --n;
                std::move(row.begin() + id - (n != 0), row.begin() + line.size() + 1, row.begin() + n);
            }
            width = renderer::MeasureText(row.data(), scale, font);
        }
        if (width <= 0 || width > available) return false;
        widest = std::max(widest, width);
    }
    const int height = renderer::TextHeight(scale, font);
    if (!height || Top + 2 * Pad + static_cast<int>(count) * (height + Gap) >= 200) return false;
    if (canvas.FillRect({Left, Top, widest + 2 * Pad, static_cast<int>(count) * (height + Gap) - Gap + 2 * Pad},
                        0xC0202020u) != renderer::Result::Added) return false;
    for (unsigned i = 0; i < count; ++i) {
        if (!Visible() || canvas.Text(Left + Pad, Top + Pad + static_cast<int>(i) * (height + Gap),
            rows[i].data(), i ? 0xFFFFFFFFu : 0xFF80D8FFu, scale, font) != renderer::Result::Added) return false;
    }
    return true;
}
}
