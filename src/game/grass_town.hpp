#pragma once
#include "game/grass_rules.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>

// しばふエディターの地図の、白黒の村の絵を作る。ゲームの絵の資源（BCLIM）を読む所は、マップエディターも使う。PC で試験する。
namespace gohan::game::grass {
enum class Format : std::uint32_t { L8 = 0, A8 = 1, La4 = 2, Rgb565 = 5, Rgba4 = 8, Etc1 = 10, Etc1A4 = 11 };
struct Picture { std::span<const std::uint8_t> data; int width = 0, height = 0; Format format{}; };
inline constexpr unsigned PictureTail = 0x28; // 絵の後ろに付く見出し

inline bool Parse(std::span<const std::uint8_t> file, Picture &out) {
    if (file.size() < PictureTail) return false;
    const auto *tail = file.data() + file.size() - PictureTail;
    if (std::memcmp(tail, "CLIM", 4)) return false;
    std::uint16_t size[2];
    std::uint32_t format;
    std::memcpy(size, tail + 0x1C, 4);
    std::memcpy(&format, tail + 0x20, 4);
    out = {file.first(file.size() - PictureTail), size[0], size[1], Format(format)};
    return true;
}
// ACNL Save Editor と同じ明るさ。足して 1 を超えるので、明るい所（水など）は白くなる。
constexpr std::uint8_t Grey(int r, int g, int b) { return std::uint8_t(std::min(255, (54 * r + 70 * g + 36 * b) / 100)); }

using Rgb = std::array<int, 3>; // 赤・緑・青（0〜255）
// ETC1 の 4×4 画素のまとまり。(x, y) の画素の色。
inline Rgb Etc1Colour(std::uint64_t word, int x, int y) {
    constexpr std::int16_t Steps[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    const auto bits = [word](int at, int count) { return int(word >> at & ((1u << count) - 1)); };
    const bool second = bits(32, 1) ? y >= 2 : x >= 2;
    const int at = x * 4 + y, step = Steps[bits(second ? 34 : 37, 3)][bits(at, 1)], add = bits(16 + at, 1) ? -step : step;
    Rgb colour;
    for (int i = 0; i < 3; ++i) {
        const int low = 40 + 8 * (2 - i);
        if (bits(33, 1)) { // 5 ビットと、2 つ目への差
            const int delta = bits(low, 3), five = (bits(low + 3, 5) + (second ? delta - (delta & 4) * 2 : 0)) & 31;
            colour[i] = five << 3 | five >> 2;
        } else colour[i] = bits(second ? low : low + 4, 4) * 17;
        colour[i] = std::clamp(colour[i] + add, 0, 255);
    }
    return colour;
}
inline std::uint8_t Etc1Grey(std::uint64_t word, int x, int y) { const auto c = Etc1Colour(word, x, y); return Grey(c[0], c[1], c[2]); }
// 絵の (x, y) の色。width は GPU に置く幅（8 の倍数）。
inline Rgb ColourAt(const Picture &p, int x, int y) {
    if (p.format == Format::Etc1) {
        // 8×8 の中に、4×4 のまとまりが 左上・右上・左下・右下 の順
        const std::size_t block = std::size_t(y / 8 * (p.width / 8) + x / 8) * 4 + std::size_t((y >> 2 & 1) * 2 + (x >> 2 & 1));
        std::uint64_t word;
        std::memcpy(&word, p.data.data() + block * 8, 8);
        return Etc1Colour(word, x & 3, y & 3);
    }
    std::uint16_t word;
    std::memcpy(&word, p.data.data() + std::size_t(Tiled(x, y, p.width)) * 2, 2);
    return {(word >> 12 & 15) * 17, (word >> 8 & 15) * 17, (word >> 4 & 15) * 17};
}
inline std::uint8_t GreyAt(const Picture &p, int x, int y) { const auto c = ColourAt(p, x, y); return Grey(c[0], c[1], c[2]); }
inline bool Usable(const Picture &p) {
    if ((p.format != Format::Etc1 && p.format != Format::Rgba4) || p.width < 8 || p.height < 8 || p.width % 8 || p.height % 8) return false;
    const auto pixels = std::size_t(p.width * p.height);
    return p.data.size() >= (p.format == Format::Etc1 ? pixels / 2 : pixels * 2);
}
inline constexpr int TownSide = 512, AcreSide = 64; // 村の絵の大きさ・1 区画の大きさ（1 マス 4 画素）
// 村の絵の (column, row) の区画へ、伸び縮みさせて写す。town は幅 TownSide の L8。
inline bool PutAcre(std::span<std::uint8_t> town, int column, int row, const Picture &p) {
    if (!Usable(p) || town.size() < std::size_t(TownSide * TownSide)) return false;
    for (int y = 0; y < AcreSide; ++y) for (int x = 0; x < AcreSide; ++x)
        town[std::size_t(Tiled(column * AcreSide + x, row * AcreSide + y, TownSide))] = GreyAt(p, x * p.width / AcreSide, y * p.height / AcreSide);
    return true;
}
} // namespace gohan::game::grass
