// 区画のつながりと、画面の資源の読み書き。
#include "game/darc.hpp"
#include "game/terrain_fit.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game;
using namespace gohan::game::terrain;
namespace {
struct Block {
    std::vector<std::uint8_t> data = std::vector<std::uint8_t>(BlockBytes);
    Block() { Fill(20); }
    void Fill(std::uint8_t v) { for (unsigned i = 0; i < 256; ++i) data[10 * i + 8] = v; }
    Block &Row(unsigned y, std::uint8_t v) { for (unsigned x = 0; x < 16; ++x) Set(x, y, v); return *this; }
    void Set(unsigned x, unsigned y, std::uint8_t v) { data[10 * (x + 16 * y) + 8] = v; }
};
Shape River(std::initializer_list<std::uint8_t> flow, const char *name = "grd_Re_0") { // 横に流れる川
    Block b;
    unsigned y = 5;
    for (const auto v : flow) b.Row(y++, v);
    return Describe(b.data.data(), name);
}
void TestFits() {
    const auto grass = Describe(Block().data.data(), "grd_F_0");
    const auto east = River({49, 32, 33, 154, 34, 49}), west = River({49, 30, 29, 150, 28, 49}, "grd_Rw_0");
    assert(grass.town && grass.tab == Tab::Grass && east.tab == Tab::River);
    assert(Fits(grass, North, grass) && Fits(east, East, east) && Fits(east, West, east) && Fits(east, North, grass));
    assert(!Fits(east, East, west) && !Fits(west, West, east)); // 流れがぶつかる
    assert(!Fits(east, East, grass) && !Fits(grass, West, east)); // 川が途切れる
    Block sea;
    sea.Row(15, 38);
    Block other;
    other.Row(0, 41);
    assert(Fits(Describe(sea.data.data(), "grd_Ms_0"), South, Describe(other.data.data(), "grd_Os_0"))); // 海の番号の違いは見ない
    assert(!Fits(Describe(sea.data.data(), "grd_Ms_0"), South, grass));
    // 線路の列: 下は陸。海につながるのは M の付く物だけ。
    Block track;
    track.Fill(15);
    track.Row(15, 170);
    const auto plain = Describe(track.data.data(), "grd_En_0"), coast = Describe(track.data.data(), "grd_Ene_M_0"), beach = Describe(other.data.data(), "grd_Me_0");
    assert(Fits(plain, South, grass) && Fits(grass, North, plain) && !Fits(plain, South, beach) && Fits(coast, South, beach));
    // 滝は、向きだけを見る。
    Block high, low;
    high.Fill(15);
    low.Fill(15);
    for (unsigned k = 0; k < 4; ++k) { high.Set(15, 4 + k, 32); low.Set(0, 8 + k, 33); }
    const auto from = Describe(high.data.data(), "grd_Ew_R_0"), to = Describe(low.data.data(), "grd_Re_F_0");
    assert(Fits(from, East, to));
    for (unsigned k = 0; k < 4; ++k) low.Set(0, 8 + k, 29);
    assert(!Fits(from, East, Describe(low.data.data(), "grd_Rw_F_0")));
}
void TestChoices() {
    Block pond;
    pond.Set(7, 7, 167);
    std::vector<Shape> shapes{Describe(Block().data.data(), "grd_F_0"), Describe(pond.data.data(), "grd_F_3"), River({49, 32, 33, 154, 34, 49}),
                              Describe(Block().data.data(), "grd_In_0"), Describe(Block().data.data(), "grd_En_i_0")};
    assert(shapes[1].tab == Tab::Pond && !shapes[3].town && !shapes[4].town);
    Map map{};
    auto c = Choices(shapes, map, At(3, 3), Tab::Fit);
    assert(c.size() == 2 && c[0].number == 0 && c[1].number == 1);
    map[At(3, 3)] = 2; // つながらない物が置いてあっても、今の物は出す
    c = Choices(shapes, map, At(3, 3), Tab::Fit);
    assert(c.size() == 3 && c[2].number == 2 && !c[2].fits);
    c = Choices(shapes, map, At(3, 3), Tab::River);
    assert(c.size() == 1 && !c[0].fits);
    for (unsigned x = 0; x < Width; ++x) map[At(x, 3)] = 2;
    c = Choices(shapes, map, At(0, 3), Tab::River);
    assert(c.size() == 1 && c[0].fits); // 端は、村の外側を見ない
}
void TestArchive() {
    darc::Writer w;
    w.Add("own_white.bclim", {1, 2, 3});
    w.Add("grd_F_0.bclim", std::vector<std::uint8_t>(200, 7));
    const auto data = w.Build();
    std::uint8_t head[28];
    std::memcpy(head, data.data(), 28);
    const auto t = darc::Table(head, data.size());
    assert(t.offset == 28 && t.bytes);
    const std::vector<std::uint8_t> table(data.begin() + t.offset, data.begin() + t.offset + t.bytes);
    darc::Entry e;
    assert(darc::Find(table, "own_white.bclim", data.size(), e) && e.bytes == 3 && e.offset % 128 == 0 && data[e.offset + 2] == 3);
    assert(darc::Find(table, "grd_F_0.bclim", data.size(), e) && e.bytes == 200 && e.offset % 128 == 0 && data[e.offset + 199] == 7 && e.offset + 200 == data.size());
    assert(!darc::Find(table, "grd_F_0", data.size(), e) && !darc::Find(table, "timg", data.size(), e) && !darc::Find(table, "own_white.bclim", 100, e));
    head[0] = 'x';
    assert(!darc::Table(head, data.size()).bytes);
}
} // namespace
int main() {
    TestFits(); TestChoices(); TestArchive();
    std::puts("terrain_fit OK");
}
