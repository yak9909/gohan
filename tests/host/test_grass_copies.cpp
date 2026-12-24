// 草の表の写しを探す所。ゲームのデータは使わず、語の表でメモリをまねる。
#include "game/grass_copies.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>

using namespace gohan::game::grass;
namespace {
constexpr std::uint32_t View = 0x30100000, Grid = 0x31FA3300, Copy = 0x1F020000;
struct Memory {
    std::map<std::uint32_t, std::uint32_t> words;
    bool Ok(std::uint32_t at, std::uint32_t bytes) const { return at >= 0x30000000 && at < 0x34000000 && bytes < 0x10000 && !(at & 3); }
    std::uint32_t Word(std::uint32_t at) const { assert(Ok(at, 4)); const auto w = words.find(at); return w == words.end() ? 0 : w->second; }
    // 区画 (x, y) のモデルのファイル。画像 1 枚。
    std::uint32_t Acre(unsigned x, unsigned y, std::uint32_t source, std::uint32_t copy) {
        const std::uint32_t file = 0x32000000 + 0x1000 * (y * Acres + x), list = file + 0x100, texture = file + 0x200, image = file + 0x300;
        words[View + AcreHolders + RowStride * y + AcreStride * x + 8] = file;
        words[file] = 0x58464743;
        words[file + 0x24] = 1;
        words[file + 0x28] = list - (file + 0x28);
        words[list + 0x1C + 12] = texture - (list + 0x1C + 12);
        words[texture] = 0x20000011;
        words[texture + 0x38] = image - (texture + 0x38);
        words[image] = words[image + 4] = 128;
        words[image + 0x0C] = source - (image + 0x0C); // 前を指す時は、負の相対になる
        words[image + 0x18] = copy;
        return file;
    }
};
std::vector<std::uint32_t> Find(const Memory &m) { std::vector<std::uint32_t> out; EachCopy(m, View, Grid, 128, [&](std::uint32_t c) { out.push_back(c); }); return out; }
} // namespace
int main() {
    Memory m;
    assert(Find(m).empty()); // まだ何も読んでいない
    m.Acre(0, 0, Grid, Copy);
    m.Acre(6, 6, Grid, Copy + 0x4000);
    assert((Find(m) == std::vector<std::uint32_t>{Copy, Copy + 0x4000}));
    m.Acre(1, 0, Grid + 0x4000, Copy + 0x8000); // 別の表（元の画像）を写した物
    m.Acre(2, 0, Grid, 0);                      // まだ準備していない
    m.Acre(3, 0, Grid, 0x31000000);             // VRAM でない
    m.Acre(4, 0, Grid, 0x1F600000 - 0x3FFC);    // 終わりをはみ出す
    const auto small = m.Acre(5, 0, Grid, Copy + 0xC000);
    m.words[small + 0x300] = 16; // 大きさが違う
    const auto broken = m.Acre(0, 1, Grid, Copy + 0x10000);
    m.words[broken] = 0; // 片付けた後
    assert(Find(m).size() == 2);
    assert(HoldersEnd == 8276 + 8 + 1848 * 6 + 264 * 7);
    std::puts("grass copies: ok");
}
