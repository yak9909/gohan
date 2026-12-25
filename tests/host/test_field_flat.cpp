// 丸く曲げてある地面のモデルを平らに開く計算と、ファイルの読み方。モデルは試験の中で作る。
#include "game/field_flat_rules.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace gohan::game::field_flat;

namespace {
constexpr Curve Town{376.92f, 60.0f / 512};
bool Near(float a, float b, float e = 0.02f) { return std::fabs(a - b) < e; }

struct File {
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(0x400);
    void Put(std::uint32_t at, std::uint32_t v) { std::memcpy(&bytes[at], &v, 4); }
    void Real(std::uint32_t at, float v) { std::memcpy(&bytes[at], &v, 4); }
    float Get(std::uint32_t at) const { float v; std::memcpy(&v, &bytes[at], 4); return v; }
};
constexpr std::uint32_t Raw = 0x200, Stride = 36, Stream = 0x40, List = 0x80, Parts = 0x90;
// 高さ h・奥行き z の点を、丸めて置く。法線は真上、接線は奥向き。
File Make(const float (*points)[2], unsigned count) {
    File f;
    f.Put(0, 0x58464743); f.Put(8, 0x05000000); f.Put(12, 0x400);
    f.Put(Stream, 0x40000002); f.Put(Stream + 4, 21); f.Put(Stream + 8, 2);
    f.Put(Stream + 0x14, count * Stride); f.Put(Stream + 0x18, Raw - (Stream + 0x18));
    f.Put(Stream + 0x24, Stride); f.Put(Stream + 0x28, 3); f.Put(Stream + 0x2C, List - (Stream + 0x2C));
    for (std::uint32_t i = 0; i < 3; ++i) {
        const auto part = Parts + i * 0x34;
        f.Put(List + i * 4, part - (List + i * 4));
        f.Put(part, 0x40000001); f.Put(part + 4, i); f.Put(part + 0x24, 0x1406); f.Put(part + 0x28, 3); f.Real(part + 0x2C, 1); f.Put(part + 0x30, i * 12);
    }
    for (unsigned i = 0; i < count; ++i) {
        const float a = points[i][1] * Town.degrees / 57.29578f, r = Town.radius + points[i][0];
        const float v[9] = {float(i), std::cos(a) * r, std::sin(a) * r, 0, std::cos(a), std::sin(a), 0, -std::sin(a), std::cos(a)};
        for (unsigned k = 0; k < 9; ++k) f.Real(Raw + i * Stride + k * 4, v[k]);
    }
    return f;
}
} // namespace

int main() {
    const float points[][2] = {{0, 0}, {112, 0}, {32, 256}, {-16, 511}, {96, 512}, {48, -30}};
    auto f = Make(points, 6);
    Sheet sheet(f.bytes.data(), 0x400);
    assert(!sheet.Done() && sheet.Flatten(Town) == 6 && sheet.Done());
    for (unsigned i = 0; i < 6; ++i) {
        const auto at = Raw + i * Stride;
        assert(f.Get(at) == float(i) && Near(f.Get(at + 4), points[i][0]) && Near(f.Get(at + 8), points[i][1]));
        assert(Near(f.Get(at + 16), 1) && Near(f.Get(at + 20), 0) && Near(f.Get(at + 28), 0) && Near(f.Get(at + 32), 1));
    }
    // 橋の見分け: 全部の点が、丸みの上にある物だけ
    const float bridge[][2] = {{60, -90}, {112, 0}, {150, 90}}, house[][2] = {{60, -90}, {-300, 0}, {150, 90}};
    auto shell = Make(bridge, 3), ground = Make(house, 3);
    assert(Sheet(shell.bytes.data(), 0x400).OnShell(Town) && !Sheet(ground.bytes.data(), 0x400).OnShell(Town));
    assert(Sheet(shell.bytes.data(), 0x400).Flatten(Town) == 3 && !Sheet(shell.bytes.data(), 0x400).OnShell(Town)); // 開いた後は、もう橋と見ない
    // 2 度目は触らない
    const auto once = f.bytes;
    assert(Sheet(f.bytes.data(), 0x400).Flatten(Town) == 0 && f.bytes == once);

    // 知らない形・途中で切れたファイル・丸みの分からない場所では、何も変えない
    const auto refuse = [&](auto spoil, Curve curve = Town, std::uint32_t size = 0x400) {
        auto g = Make(points, 6);
        spoil(g);
        const auto before = g.bytes;
        assert(Sheet(g.bytes.data(), size).Flatten(curve) == 0 && g.bytes == before);
    };
    refuse([](File &g) { g.Put(0, 0); });
    refuse([](File &g) { g.Put(Parts + 0x24, 0x1402); });       // 位置が整数
    refuse([](File &g) { g.Put(Stream + 0x14, 0x10000); });     // 頂点がファイルの外
    refuse([](File &g) { g.Put(Stream + 0x18, 0x7FFFFFF0); });
    refuse([](File &g) { g.Put(Stream + 0x24, 0); });
    refuse([](File &g) { g.Put(List, 0x7FFFFFFF); });
    refuse([](File &g) { g.Put(Parts + 0x34 + 0x30, 30); });    // 法線が 1 頂点をはみ出す
    refuse([](File &) {}, Curve{0, 0});
    refuse([](File &) {}, Town, 0x100);
    refuse([](File &) {}, Town, 4);
    std::puts("field_flat OK");
}
