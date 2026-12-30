// マップエディター: 地図の絵・触れる所・最近使ったアイテム。
// 引数に「村の絵（448×384 の RGB565）・コマ 2 枚の BCLIM・マスの表・出力先」を渡すと、手元の見本の絵を描く。
#include "features/map_editor/recent.hpp"
#include "game/map_board.hpp"
#include "map_layout.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
using namespace gohan;
namespace map = game::map;
namespace grass = game::grass;
using features::map_editor::Recents;
using map::Part;

namespace {
constexpr std::uint16_t Green = map::Pack(0, 200, 0), Red = map::Pack(255, 0, 0);
struct Bench {
    map::Town town;
    std::array<map::Sprite, map::Kinds> chips;
    std::vector<std::uint16_t> out = std::vector<std::uint16_t>(std::size_t(map::Width * map::Height));
    Bench() {
        town.full.assign(std::size_t(map::Town::W * map::Town::H), Green);
        town.Finish();
        for (auto &chip : chips) { chip.colour.fill(Red); chip.alpha.fill(0); chip.half_colour.fill(Red); chip.half_alpha.fill(0); }
        for (auto &chip : chips) { // 真ん中の 20 画素角。右と下の端は影
            for (int y = 6; y < 26; ++y) for (int x = 6; x < 26; ++x) chip.alpha[std::size_t(y * 32 + x)] = 255;
            for (int y = 3; y < 13; ++y) for (int x = 3; x < 13; ++x) chip.half_alpha[std::size_t(y * 16 + x)] = 255;
        }
    }
    std::uint16_t At(int x, int y) const { return out[std::size_t(y * map::Width + x)]; }
    void Draw(int tile, int left, int top, const std::vector<map::Cell> &cells) { map::Render({&town, &chips, tile, left, top, cells}, out); }
};
std::vector<map::Cell> Empty(int tile) { return std::vector<map::Cell>(std::size_t(map::Width / tile * (map::Height / tile))); }

void Colours() {
    assert(map::Pack(255, 255, 255) == 0xFFFF && map::Pack(255, 0, 0) == 0xF800);
    assert(map::Mix(Green, Red, 0) == Green && map::Mix(Green, Red, 255) == Red);
    assert(map::Mix(0, 0xFFFF, 128) == map::Pack(128, 128, 128));
}
void Pictures() {
    // ETC1A4: まとまりの並びと、濃さの向き。左上のまとまりだけ、濃さが 横の番号 * 4 + 縦の番号
    std::vector<std::uint8_t> data(map::IconBytes);
    std::uint64_t alpha = 0;
    for (std::uint64_t i = 0; i < 16; ++i) alpha |= i << 4 * i;
    std::memcpy(data.data(), &alpha, 8);
    const std::uint64_t red = std::uint64_t(0xFF) << 56; // 4 ビットの色 2 つとも赤 15
    std::memcpy(data.data() + 8, &red, 8);
    const auto s = std::make_unique<map::Sprite>();
    assert(map::DecodeIcon(data, *s));
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) assert(s->alpha[std::size_t(y * 32 + x)] == (x * 4 + y) * 17 && s->colour[std::size_t(y * 32 + x)] == map::Pack(255, 2, 2));
    assert(s->alpha[4] == 0 && s->half_alpha[0] == (0 + 4 * 17 + 17 + 5 * 17 + 2) / 4 && s->half_colour[0] == map::Pack(255, 2, 2));
    assert(!map::DecodeIcon(std::span(data).first(100), *s));
    // 濃淡の絵: 上の 4 ビットが明るさ、下が濃さ
    std::vector<std::uint8_t> shade(32 * 32, 0xFF);
    shade[0] = 0x0F; shade[1] = 0xF0;
    assert(map::DecodeChip({shade, 32, 32, grass::Format::La4}, {10, 20, 30}, {250, 240, 230}, 200, *s));
    assert(s->colour[0] == map::Pack(10, 20, 30) && s->alpha[0] == 200 && s->alpha[1] == 0 && s->colour[2] == map::Pack(250, 240, 230));
    assert(!map::DecodeChip({shade, 32, 32, grass::Format::A8}, {}, {}, 255, *s));
    // 区画は、伸び縮みさせて村の絵の自分の所へ入る
    map::Town town;
    std::vector<std::uint8_t> small(32 * 32 * 2, 0xFF);
    assert(town.PutAcre(6, 5, {small, 32, 32, grass::Format::Rgba4}) && town.full.back() == 0xFFFF && town.full[std::size_t(5 * 64 * map::Town::W + 6 * 64)] == 0xFFFF && town.full[std::size_t(5 * 64 * map::Town::W + 6 * 64 - 1)] == 0);
    assert(!town.PutAcre(7, 0, {small, 32, 32, grass::Format::Rgba4}));
    town.Finish();
    assert(town.half.back() == 0xFFFF && town.half[0] == 0);
}
// 絵の 1 画素が、どの倍率でも正しいマスに出る
void Ground() {
    Bench b;
    b.town.full[std::size_t((30 * 4 + 1) * map::Town::W + 40 * 4 + 2)] = Red; // マス (40, 30) の中の (2, 1)
    b.town.Finish();
    b.Draw(24, 38, 28, Empty(24));
    for (int y = 0; y < map::Height; ++y) for (int x = 0; x < map::Width; ++x) if (x % 24 && y % 24) // 線を除く
        assert(b.At(x, y) == (x >= 2 * 24 + 12 && x < 2 * 24 + 18 && y >= 2 * 24 + 6 && y < 2 * 24 + 12 ? Red : Green));
    b.Draw(12, 38, 28, Empty(12));
    assert(b.At(2 * 12 + 6, 2 * 12 + 3) == Red && b.At(2 * 12 + 9, 2 * 12 + 3) == Green);
    b.Draw(4, 38, 28, Empty(4));
    assert(b.At(2 * 4 + 2, 2 * 4 + 1) == Red);
    b.Draw(2, 4, 12, Empty(2)); // 半分の絵: 混ざった色が、マス (40, 30) の右上の画素に出る
    assert(b.At(36 * 2 + 1, 18 * 2) != Green && b.At(36 * 2, 18 * 2) == Green && b.At(36 * 2 + 1, 18 * 2 + 1) == Green);
}
void Grid() {
    Bench b;
    b.Draw(24, 10, 10, Empty(24));
    assert(b.At(24, 5) != Green && b.At(23, 5) == Green && b.At(25, 5) == Green && b.At(0, 5) == Green); // 左の端の線は、枠に付くので引かない
    b.Draw(4, 10, 10, Empty(4)); // 縮小したら、区画の境目だけ
    assert(b.At(6 * 4, 5) != Green && b.At(4, 5) == Green && b.At(22 * 4, 5) != Green);
}
void Chips() {
    Bench b;
    auto cells = Empty(24);
    cells[9 * 2 + 3] = {nullptr, map::Fgobj, true, false, false};
    b.Draw(24, 10, 10, cells);
    // 影の 1 画素を除いた面が、線の内側（線は左と上の 1 画素）の真ん中に来る
    int first = 0, last = 0;
    for (int x = 3 * 24 + 1; x < 4 * 24; ++x) if (b.At(x, 2 * 24 + 12) == Red) { if (!first) first = x; last = x; }
    assert(first == 3 * 24 + 3 && last == 4 * 24 - 2);          // 左のすき間 2、右は影 1 を入れて 1
    assert((first - (3 * 24 + 1)) == (4 * 24 - 1) - (last - 1)); // 影を除くと、左右のすき間が同じ
    // 絵があれば、絵を真ん中に。端のマスの絵は、地図の外へはみ出さない（書いても壊れない）
    const auto icon = std::make_unique<map::Sprite>();
    icon->colour.fill(0xFFFF); icon->alpha.fill(255); icon->half_colour.fill(0xFFFF); icon->half_alpha.fill(255);
    for (auto &c : cells) c = {icon.get(), map::Yellow, true, true, true};
    b.Draw(24, 10, 10, cells);
    for (const auto c : b.out) assert(c == 0xFFFF);
    // 小さい時は種類の色。何も無いマスは地面のまま
    for (const int tile : {4, 2}) {
        auto small = Empty(tile);
        small[1] = {nullptr, map::Flower, true, false, false};
        small[2] = {nullptr, 0, false, true, false};
        b.Draw(tile, 1, 1, small);
        const auto &flower = map::ChipColours[map::Flower].light, &house = map::ChipColours[map::Building].light;
        assert(b.At(0, 0) == Green && b.At(tile, 0) == map::Pack(flower.r, flower.g, flower.b) && b.At(2 * tile, 0) == map::Pack(house.r, house.g, house.b) && b.At(3 * tile, 0) == Green);
    }
}
void Tiles() {
    std::vector<std::uint16_t> from(std::size_t(map::Width * map::Height)), to(std::size_t(map::Side * map::Side));
    for (std::size_t i = 0; i < from.size(); ++i) from[i] = std::uint16_t(i * 7 + 1);
    map::Tile(from, reinterpret_cast<std::uint8_t *>(to.data()));
    for (int y = 0; y < map::Height; ++y) for (int x = 0; x < map::Width; ++x) assert(to[std::size_t(grass::Tiled(x, y, map::Side))] == from[std::size_t(y * map::Width + x)]);
}
void Hits() {
    using namespace map::layout;
    for (unsigned i = 0; i < map::ButtonCount; ++i) {
        const auto &b = Buttons[i];
        assert((map::HitTest(int(b.x + b.w / 2), int(b.y + b.h / 2), false) == map::Hit{Part(i)}));
    }
    assert(map::HitTest(MapX, MapY, false).part == Part::Map && map::HitTest(MapX + MapW - 1, MapY + 70, false).part == Part::Map && map::HitTest(MapX + MapW, MapY + 70, false).part == Part::None);
    // 持ち物を開いている間は、穴と、下の欄だけ
    for (int i = 0; i < map::layout::Slots; ++i) assert((map::HitTest(BagX + i % BagColumns * BagDx, BagRows[i / BagColumns], true) == map::Hit{Part::Slot, i}));
    for (int y = 0; y < 240; ++y) for (int x = 0; x < 320; ++x) {
        const auto hit = map::HitTest(x, y, true);
        assert(hit.part == Part::Slot || hit.part == Part::Smaller || hit.part == Part::Larger || hit.part == Part::Item || hit.part == Part::None);
        assert((hit.part == Part::Slot) == (hit.slot >= 0 && hit.slot < map::layout::Slots));
    }
}
void RecentItems() {
    Recents r;
    assert(r.List().empty() && r.Use({0x2001, 0}) && !r.Use({0x2001, 0}) && r.List().size() == 1);
    assert(r.Use({0x2001, 0x8000}) && r.List().size() == 2); // 旗が違えば、別の物
    for (std::uint32_t i = 0; i < 9; ++i) assert(r.Use({0x2100 + i, 0}));
    assert(r.List().size() == Recents::Size && r.List()[0].id == 0x2108 && r.List()[7].id == 0x2101);
    assert(r.Use({0x2104, 0}) && r.List().size() == Recents::Size && r.List()[0].id == 0x2104 && r.List()[1].id == 0x2108 && r.List()[4].id == 0x2105 && r.List()[5].id == 0x2103);
    const auto saved = r.Save();
    Recents back;
    assert(back.Load(saved) && back.List().size() == r.List().size() && back.List()[3] == r.List()[3]);
    auto broken = saved;
    broken[4] = 9;
    Recents kept;
    kept.Use({5, 0});
    assert(!kept.Load(broken) && !kept.Load(std::span(saved).first(20)) && !kept.Load({}) && kept.List().size() == 1);
    broken = saved;
    broken[10] = 1; // 番号の範囲の外
    assert(!kept.Load(broken));
}

std::vector<std::uint8_t> Read(const char *path) {
    std::vector<std::uint8_t> out;
    if (auto *f = std::fopen(path, "rb")) {
        for (int c; (c = std::fgetc(f)) != EOF;) out.push_back(std::uint8_t(c));
        std::fclose(f);
    }
    return out;
}
// マスの表: 倍率（1 マスの画素）・左・上（各 4 バイト）、見える所のマスごとに 種類・旗（1 = 物、2 = 建物、4 = 選択）・絵の番号 + 1（各 4 バイト）、続けて絵（1,024 バイトずつ）。
int DrawSample(char **argv) {
    map::Town town;
    const auto ground = Read(argv[1]), round = Read(argv[2]), square = Read(argv[3]), table = Read(argv[4]);
    town.full.resize(std::size_t(map::Town::W * map::Town::H));
    if (ground.size() != town.full.size() * 2) return 1;
    std::memcpy(town.full.data(), ground.data(), ground.size());
    town.Finish();
    grass::Picture item, house;
    if (!grass::Parse(round, item) || !grass::Parse(square, house)) return 2;
    std::array<map::Sprite, map::Kinds> chips;
    for (unsigned k = 0; k < map::Kinds; ++k)
        if (!map::DecodeChip(k == map::Building ? house : item, map::ChipColours[k].dark, map::ChipColours[k].light, k == map::Building ? 200 : 255, chips[k])) return 3;
    std::int32_t head[3];
    std::memcpy(head, table.data(), 12);
    std::vector<map::Cell> cells(std::size_t(map::Width / head[0] * (map::Height / head[0])));
    const std::size_t icons = 12 + cells.size() * 12;
    std::vector<map::Sprite> sprites((table.size() - icons) / map::IconBytes);
    for (std::size_t i = 0; i < sprites.size(); ++i) map::DecodeIcon(std::span(table).subspan(icons + i * map::IconBytes, map::IconBytes), sprites[i]);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        std::int32_t v[3];
        std::memcpy(v, table.data() + 12 + i * 12, 12);
        cells[i] = {v[2] ? &sprites[std::size_t(v[2] - 1)] : nullptr, std::uint8_t(v[0]), (v[1] & 1) != 0, (v[1] & 2) != 0, (v[1] & 4) != 0};
    }
    std::vector<std::uint16_t> out(std::size_t(map::Width * map::Height));
    map::Render({&town, &chips, head[0], head[1], head[2], cells}, out);
    auto *f = std::fopen(argv[5], "wb");
    if (!f) return 4;
    std::fwrite(out.data(), 2, out.size(), f);
    std::fclose(f);
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    if (argc == 6) return DrawSample(argv);
    Colours();
    Pictures();
    Ground();
    Grid();
    Chips();
    Tiles();
    Hits();
    RecentItems();
    std::puts("test_map_picture: ok");
}
