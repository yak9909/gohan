#pragma once
#include <array>
#include <cstddef>
#include <string_view>

// 上画面の左下に出す文を、2 行までに分ける。PC で試験する。
namespace gohan::game::turn_panel {
inline constexpr std::size_t RowCells = 42; // 1 行に入る半角の数
constexpr std::size_t Cells(std::u16string_view text) {
    std::size_t n = 0;
    for (const char16_t c : text) n += c < 0x80 ? 1 : 2;
    return n;
}
// 1 行に入れば下の行だけ。入らなければ、句読点の後で切る。切れる所が無ければ、入る所まで。
constexpr std::array<std::u16string_view, 2> SplitRows(std::u16string_view text) {
    if (Cells(text) <= RowCells) return {std::u16string_view{}, text};
    std::size_t fit = 0, cut = 0;
    for (std::size_t i = 1; i <= text.size() && Cells(text.substr(0, i)) <= RowCells; ++i) {
        fit = i;
        if ((text[i - 1] == u'、' || text[i - 1] == u'。' || text[i - 1] == u' ') && Cells(text.substr(i)) <= RowCells) cut = i;
    }
    if (!cut) cut = fit;
    return {text.substr(0, cut), text.substr(cut)};
}
} // namespace gohan::game::turn_panel
