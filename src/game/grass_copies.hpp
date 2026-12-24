#pragma once
#include <cstdint>

// 地面が描く時に使う、草の表の写しを探す。
// ゲームは、区画のモデルを準備する時に、画像の元を草の表に差し替えてから VRAM へ写す。以後、表を書き替えても画面は変わらない。
// 写しは区画ごとにあり、どれも表の全体（128×128）。画像の元が今の表を指している物だけを、その写しとみなす。
namespace gohan::game::grass {
inline constexpr unsigned Acres = 7, AcreStride = 264, RowStride = 1848;
inline constexpr std::uint32_t AcreHolders = 8276 + 8, HoldersEnd = AcreHolders + RowStride * (Acres - 1) + AcreStride * Acres;
// Memory: Ok(番地, 長さ) と Word(番地)。found(写しの番地) を、見つけた数だけ呼ぶ。
template <class Memory, class Found> void EachCopy(const Memory &memory, std::uint32_t view, std::uint32_t grid, std::uint32_t side, Found found) {
    constexpr std::uint32_t VramFirst = 0x1F000000, VramLast = 0x1F600000, ImageTexture = 0x20000011, Magic = 0x58464743; // "CGFX"
    const auto follow = [&](std::uint32_t at) { const auto step = memory.Word(at); return step ? at + step : 0u; };
    if (!memory.Ok(view, HoldersEnd)) return;
    for (unsigned y = 0; y < Acres; ++y) for (unsigned x = 0; x < Acres; ++x) {
        const auto file = memory.Word(view + AcreHolders + RowStride * y + AcreStride * x + 8);
        if (!memory.Ok(file, 0x30) || memory.Word(file) != Magic) continue;
        const auto count = memory.Word(file + 0x24), list = follow(file + 0x28);
        if (!count || count > 64 || !memory.Ok(list, 0x1C + 16 * count)) continue;
        for (unsigned i = 0; i < count; ++i) {
            const auto texture = follow(list + 0x1C + 16 * i + 12);
            if (!memory.Ok(texture, 0x3C) || memory.Word(texture) != ImageTexture) continue;
            const auto image = follow(texture + 0x38);
            if (!memory.Ok(image, 0x20) || memory.Word(image) != side || memory.Word(image + 4) != side || follow(image + 0x0C) != grid) continue;
            const auto copy = memory.Word(image + 0x18);
            if (copy >= VramFirst && copy <= VramLast - side * side) found(copy);
        }
    }
}
} // namespace gohan::game::grass
