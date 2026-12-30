#pragma once
#include "game/grass_town.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

// マップエディターの地図の絵を作る。村の絵の上に、線・アイテムの絵・コマを重ねる。ゲームに触らない（PC で試験する）。
// 色は RGB565。
namespace gohan::game::map {
inline constexpr int Width = 216, Height = 168, Side = 256; // 地図の欄と、貼る絵の一辺
inline constexpr int Columns = 7, Rows = 6;                 // 村の区画
inline constexpr int AcreCells = 16, CellsX = Columns * AcreCells, CellsY = Rows * AcreCells;
inline constexpr int IconSide = 32, IconBytes = 1024;       // アイテムの絵（ETC1A4）
inline constexpr int IconTile = 12;                         // 1 マスがこれより小さい時は、種類の色の四角で出す

constexpr std::uint16_t Pack(int r, int g, int b) { return std::uint16_t(r >> 3 << 11 | g >> 2 << 5 | b >> 3); }
// a は 0〜255。
constexpr std::uint16_t Mix(std::uint16_t under, std::uint16_t over, unsigned a) {
    if (a >= 255) return over;
    const auto part = [a](unsigned u, unsigned o) { return (u * (255 - a) + o * a + 127) / 255; };
    return std::uint16_t(part(under >> 11, over >> 11) << 11 | part(under >> 5 & 63, over >> 5 & 63) << 5 | part(under & 31, over & 31));
}

// 重ねる絵。32 画素角と、その半分。
struct Sprite {
    std::array<std::uint16_t, IconSide * IconSide> colour;
    std::array<std::uint8_t, IconSide * IconSide> alpha;
    std::array<std::uint16_t, IconSide * IconSide / 4> half_colour;
    std::array<std::uint8_t, IconSide * IconSide / 4> half_alpha;
};
struct Shade { std::uint8_t r, g, b; };
bool DecodeIcon(std::span<const std::uint8_t> etc1a4, Sprite &out);
// 白黒の濃淡の絵を、2 色の間の色で塗る。opacity は 0〜255。
bool DecodeChip(const grass::Picture &picture, Shade dark, Shade light, int opacity, Sprite &out);

// コマの種類。並びは features の rules::Chip と同じ。
enum Kind : std::uint8_t { Weed, Fgobj, Rock, Flower, Yellow, Buried, Design, Building, Kinds };
struct Colours { Shade dark, light; };
inline constexpr Colours ChipColours[Kinds] = {
    {{63, 147, 15}, {180, 255, 20}},              // 雑草・クローバー（ゲームのコマの色）
    {{0x1C, 0x4F, 0x07}, {0x5D, 0xAE, 0x12}},     // 村の物体
    {{0x5A, 0x5A, 0x55}, {0xC0, 0xC0, 0xB8}},     // 岩
    {{0x8C, 0x3C, 0x64}, {0xFF, 0x9C, 0xCC}},     // 花
    {{0x7A, 0x5C, 0x00}, {0xF0, 0xC0, 0x00}},     // アイテム
    {{0x4A, 0x2C, 0x10}, {0xB0, 0x78, 0x40}},     // 埋まっている
    {{0x1E, 0x5C, 0x8C}, {0x60, 0xB0, 0xE8}},     // マイデザイン
    {{0x7A, 0x3E, 0x10}, {0xFF, 0xA0, 0x3C}},     // 建物
};

// 村の絵。1 マス 4 画素と、その半分。
struct Town {
    static constexpr int Pixels = 4, W = CellsX * Pixels, H = CellsY * Pixels;
    std::vector<std::uint16_t> full, half;
    bool PutAcre(int column, int row, const grass::Picture &picture); // 伸び縮みさせて写す
    void Finish();                                                    // 全部写したら、半分の絵を作る
};

struct Cell {
    const Sprite *icon = nullptr; // 無ければコマ
    std::uint8_t kind = 0;
    bool any = false, house = false, chosen = false; // 物がある・建物がある・選んでいる（運んでいる）
};
struct Scene {
    const Town *town = nullptr;
    const std::array<Sprite, Kinds> *chips = nullptr;
    int tile = 24, left = 0, top = 0; // 1 マスの画素（2・4・12・24）と、見える所の左上のマス
    std::span<const Cell> cells;      // 見える所のマス。左上から横の順
};
// out は Width × Height。左上から横の順。
void Render(const Scene &scene, std::span<std::uint16_t> out);
// GPU に貼る並び（Side 画素角）へ。to は 2 * Side * Side バイト。
void Tile(std::span<const std::uint16_t> from, std::uint8_t *to);
} // namespace gohan::game::map
