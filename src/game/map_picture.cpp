#include "game/map_picture.hpp"
#include <algorithm>
#include <cstring>

namespace gohan::game::map {
namespace {
constexpr std::uint16_t White = 0xFFFF, Chosen = Pack(255, 226, 90), Earth = Pack(0x8A, 0x58, 0x28);
constexpr unsigned CellLine = 80, AcreLine = 120, Under = 170; // 線と、絵の下に敷く色の濃さ
constexpr int HouseOpacity = 200;
constexpr int ChipShift = 1; // コマは右と下の端が影、マスは左と上の端が線なので、この分だけ寄せると見える面が真ん中に来る
constexpr std::uint16_t Colour(Shade s) { return Pack(s.r, s.g, s.b); }

// 半分の絵: 2×2 画素を、濃さの重みを付けてならす。
void Halve(Sprite &s) {
    constexpr int Half = IconSide / 2;
    for (int y = 0; y < Half; ++y) for (int x = 0; x < Half; ++x) {
        unsigned r = 0, g = 0, b = 0, a = 0;
        for (int k = 0; k < 4; ++k) {
            const auto at = std::size_t((2 * y + k / 2) * IconSide + 2 * x + k % 2);
            const unsigned c = s.colour[at], w = s.alpha[at];
            r += (c >> 11) * w; g += (c >> 5 & 63) * w; b += (c & 31) * w; a += w;
        }
        const auto to = std::size_t(y * Half + x);
        s.half_alpha[to] = std::uint8_t((a + 2) / 4);
        s.half_colour[to] = a ? std::uint16_t((r + a / 2) / a << 11 | (g + a / 2) / a << 5 | (b + a / 2) / a) : std::uint16_t(0);
    }
}
struct Canvas {
    std::span<std::uint16_t> out;
    void Dot(int x, int y, std::uint16_t colour, unsigned alpha) {
        if (x < 0 || y < 0 || x >= Width || y >= Height || !alpha) return;
        auto &at = out[std::size_t(y * Width + x)];
        at = Mix(at, colour, alpha);
    }
    void Box(int x, int y, int w, int h, std::uint16_t colour, unsigned alpha = 255) {
        for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) Dot(i, j, colour, alpha);
    }
    // (x, y) は絵の中心。
    void Put(const Sprite &s, int x, int y, bool half) {
        const int side = half ? IconSide / 2 : IconSide;
        const auto *colour = half ? s.half_colour.data() : s.colour.data();
        const auto *alpha = half ? s.half_alpha.data() : s.alpha.data();
        for (int j = 0; j < side; ++j) for (int i = 0; i < side; ++i) Dot(x - side / 2 + i, y - side / 2 + j, colour[j * side + i], alpha[j * side + i]);
    }
};
void Ground(const Scene &s, std::span<std::uint16_t> out) {
    const bool half = s.tile < Town::Pixels;
    const auto &from = half ? s.town->half : s.town->full;
    const int per = half ? Town::Pixels / 2 : Town::Pixels, width = Town::W / (half ? 2 : 1), step = s.tile / per; // 絵の 1 画素が、画面の何画素か
    for (int y = 0; y < Height; ++y) {
        auto *to = &out[std::size_t(y * Width)];
        const auto *row = &from[std::size_t((s.top * per + y / step) * width + s.left * per)];
        for (int x = 0; x < Width; ++x) to[x] = row[x / step];
    }
}
void Lines(const Scene &s, Canvas &canvas) {
    const bool near = s.tile >= IconTile;
    const unsigned alpha = near ? CellLine : AcreLine;
    const int step = near ? 1 : AcreCells;
    for (int i = 1; i * s.tile < Width; ++i) if ((s.left + i) % step == 0) canvas.Box(i * s.tile, 0, 1, Height, White, alpha);
    for (int j = 1; j * s.tile < Height; ++j) if ((s.top + j) % step == 0) canvas.Box(0, j * s.tile, Width, 1, White, alpha);
}
// 小さい時: 種類の色の四角。4 画素の時は右と下に濃い線。
void Dots(const Scene &s, Canvas &canvas, int columns) {
    for (std::size_t k = 0; k < s.cells.size(); ++k) {
        const auto &c = s.cells[k];
        const int x = int(k) % columns * s.tile, y = int(k) / columns * s.tile;
        if (c.house) canvas.Box(x, y, s.tile, s.tile, Colour(ChipColours[Building].light));
        if (c.any) {
            const auto &colours = ChipColours[c.kind];
            const bool edge = s.tile >= 4;
            canvas.Box(x, y, s.tile, s.tile, Colour(edge || c.kind == Fgobj ? colours.dark : colours.light)); // 村の物体の明るい色は、草と見分けられない
            if (edge) canvas.Box(x, y, s.tile - 1, s.tile - 1, Colour(colours.light));
            if (c.chosen) canvas.Box(x, y, s.tile, s.tile, Chosen, Under);
        }
    }
}
void Icons(const Scene &s, Canvas &canvas, int columns) {
    const bool half = s.tile < 24;
    const auto at = [&](std::size_t k) { return std::pair{int(k) % columns * s.tile, int(k) / columns * s.tile}; };
    const int middle = s.tile / 2;
    for (std::size_t k = 0; k < s.cells.size(); ++k)
        if (s.cells[k].house) { const auto [x, y] = at(k); canvas.Put((*s.chips)[Building], x + middle + ChipShift, y + middle + ChipShift, half); }
    for (std::size_t k = 0; k < s.cells.size(); ++k) {
        const auto &c = s.cells[k];
        if (!c.any) continue;
        const auto [x, y] = at(k);
        if (c.chosen) canvas.Box(x + 1, y + 1, s.tile - 1, s.tile - 1, Chosen, Under);
        if (c.kind == Buried) canvas.Box(x + 1, y + 1, s.tile - 1, s.tile - 1, Earth, Under);
        if (c.icon) canvas.Put(*c.icon, x + middle, y + middle, half);
        else canvas.Put((*s.chips)[c.kind], x + middle + ChipShift, y + middle + ChipShift, half);
    }
}
} // namespace

bool DecodeIcon(std::span<const std::uint8_t> data, Sprite &out) {
    if (data.size() < IconBytes) return false;
    for (int y = 0; y < IconSide; ++y) for (int x = 0; x < IconSide; ++x) {
        // 8×8 の中に、4×4 のまとまりが 左上・右上・左下・右下 の順。まとまりは 濃さ 8 バイト・色 8 バイト。
        const std::size_t block = std::size_t(y / 8 * (IconSide / 8) + x / 8) * 4 + std::size_t((y >> 2 & 1) * 2 + (x >> 2 & 1));
        std::uint64_t alpha, colour;
        std::memcpy(&alpha, data.data() + block * 16, 8);
        std::memcpy(&colour, data.data() + block * 16 + 8, 8);
        const auto c = grass::Etc1Colour(colour, x & 3, y & 3);
        const auto to = std::size_t(y * IconSide + x);
        out.colour[to] = Pack(c[0], c[1], c[2]);
        out.alpha[to] = std::uint8_t((alpha >> 4 * ((x & 3) * 4 + (y & 3)) & 15) * 17);
    }
    Halve(out);
    return true;
}
bool DecodeChip(const grass::Picture &p, Shade dark, Shade light, int opacity, Sprite &out) {
    if (p.format != grass::Format::La4 || p.width != IconSide || p.height != IconSide || p.data.size() < std::size_t(IconSide * IconSide)) return false;
    for (int y = 0; y < IconSide; ++y) for (int x = 0; x < IconSide; ++x) {
        const int v = p.data[std::size_t(grass::Tiled(x, y, IconSide))], l = (v >> 4) * 17;
        const auto part = [l](int from, int to) { return (from * (255 - l) + to * l + 127) / 255; };
        const auto to = std::size_t(y * IconSide + x);
        out.colour[to] = Pack(part(dark.r, light.r), part(dark.g, light.g), part(dark.b, light.b));
        out.alpha[to] = std::uint8_t((v & 15) * 17 * opacity / 255);
    }
    Halve(out);
    return true;
}
bool Town::PutAcre(int column, int row, const grass::Picture &p) {
    constexpr int Acre = AcreCells * Pixels;
    if (!grass::Usable(p) || column < 0 || row < 0 || column >= Columns || row >= Rows) return false;
    full.resize(std::size_t(W * H));
    for (int y = 0; y < Acre; ++y) for (int x = 0; x < Acre; ++x) {
        const auto c = grass::ColourAt(p, x * p.width / Acre, y * p.height / Acre);
        full[std::size_t((row * Acre + y) * W + column * Acre + x)] = Pack(c[0], c[1], c[2]);
    }
    return true;
}
void Town::Finish() {
    half.resize(std::size_t(W / 2 * (H / 2)));
    for (int y = 0; y < H / 2; ++y) for (int x = 0; x < W / 2; ++x) {
        unsigned r = 0, g = 0, b = 0;
        for (int k = 0; k < 4; ++k) {
            const unsigned c = full[std::size_t((2 * y + k / 2) * W + 2 * x + k % 2)];
            r += c >> 11; g += c >> 5 & 63; b += c & 31;
        }
        half[std::size_t(y * (W / 2) + x)] = std::uint16_t((r + 2) / 4 << 11 | (g + 2) / 4 << 5 | (b + 2) / 4);
    }
}
void Render(const Scene &s, std::span<std::uint16_t> out) {
    Canvas canvas{out};
    Ground(s, out);
    const int columns = Width / s.tile;
    if (s.tile < IconTile) { Dots(s, canvas, columns); Lines(s, canvas); }
    else { Lines(s, canvas); Icons(s, canvas, columns); }
}
void Tile(std::span<const std::uint16_t> from, std::uint8_t *to) {
    std::uint16_t across[8], down[8]; // 8×8 のまとまりの中の並び
    for (int i = 0; i < 8; ++i) { across[i] = std::uint16_t(grass::Morton(i, 0)); down[i] = std::uint16_t(grass::Morton(0, i)); }
    auto *out = reinterpret_cast<std::uint16_t *>(to);
    for (int y = 0; y < Height; ++y) {
        const auto *row = &from[std::size_t(y * Width)];
        auto *line = out + y / 8 * Side * 8 + down[y & 7];
        for (int x = 0; x < Width; ++x) line[x / 8 * 64 + across[x & 7]] = row[x];
    }
}
} // namespace gohan::game::map
