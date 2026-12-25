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
void TestMatrices() {
    // 建物: 少し横を向けて、高さ 96・奥行き 1500 に置く
    const float c = std::cos(0.7f), s = std::sin(0.7f);
    const Matrix flat{{c, 0, s, 800, 0, 1, 0, 96, -s, 0, c, 1500}};
    const Matrix bent = Bent(Town, flat), back = Straight(Town, bent, 1500);
    for (unsigned i = 0; i < 12; ++i) assert(Near(back.v[i], flat.v[i], 0.01f));
    // 村の北の端から南の端まで。丸みは 1 周する
    for (float z = 16; z < 3072; z += 16) for (const float off : {-400.0f, 0.0f, 400.0f}) {
        Matrix at = flat;
        at.v[11] = z;
        const Matrix again = Straight(Town, Bent(Town, at), z + off);
        for (unsigned i = 0; i < 12; ++i) assert(Near(again.v[i], at.v[i], 0.05f));
    }
    // 建物の中の点を動かした結果は、頂点を丸める計算と、根元の近くで一致する
    float point[3] = {800, 96, 1500};
    Roll(Town, point, nullptr, nullptr);
    assert(Near(bent.v[3], point[0]) && Near(bent.v[7], point[1]) && Near(bent.v[11], point[2]));
    float up[3] = {800, 96 + 50, 1500}; // 50 上の点
    Roll(Town, up, nullptr, nullptr);
    assert(Near(bent.v[5] * 50 + bent.v[7], up[1]) && Near(bent.v[9] * 50 + bent.v[11], up[2]));
    // 橋: 丸い時の頂点と行列の組と、平らな時の組が、同じ所に来る
    const Matrix round = BridgeMatrix(Town, 700, 1200, false), level = BridgeMatrix(Town, 700, 1200, true);
    float vertex[3] = {5, 100, 40}, want[3] = {5, 100, 40 + 1200};
    assert(level.v[3] == 700 && level.v[7] == 0 && level.v[11] == 1200 && round.v[7] == 0 && round.v[11] == 0);
    Roll(Town, vertex, nullptr, nullptr);
    Roll(Town, want, nullptr, nullptr);
    assert(Near(round.v[5] * vertex[1] + round.v[6] * vertex[2], want[1], 0.05f) && Near(round.v[9] * vertex[1] + round.v[10] * vertex[2], want[2], 0.05f));
    // 影の命令の中の並び
    std::uint32_t words[20] = {0x80000012, 0x000F02C0, 0, 0x00BF02C1};
    ShadowMatrix shadow(words);
    Matrix m;
    for (unsigned i = 0; i < 12; ++i) m.v[i] = float(i + 1);
    assert(shadow.Write(m) && words[0] == 0x80000012 && words[1] == 0x000F02C0 && words[3] == 0x00BF02C1 && !words[15]);
    const auto real = [&](unsigned i) { float v; std::memcpy(&v, &words[i], 4); return v; };
    assert(real(2) == 4 && real(4) == 3 && real(6) == 1 && real(7) == 8 && real(10) == 5 && real(11) == 12 && real(14) == 9);
    Matrix read{};
    assert(shadow.Read(read) && !std::memcmp(&read, &m, sizeof(m)));
    words[3] = 0;
    assert(!shadow.Read(read) && !shadow.Write(m) && !ShadowMatrix({words, 14}).Read(read));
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

    // 丸い形に戻すと、元の値に戻る。戻した物は、もう 1 度開ける
    const auto original = Make(points, 6);
    assert(Sheet(f.bytes.data(), 0x400).Bend(Town) == 6 && !Sheet(f.bytes.data(), 0x400).Done());
    for (unsigned i = 0; i < 6 * 9; ++i) assert(Near(f.Get(Raw + i * 4), original.Get(Raw + i * 4), 0.005f));
    const auto bent = f.bytes;
    assert(Sheet(f.bytes.data(), 0x400).Bend(Town) == 0 && f.bytes == bent);
    for (int turn = 0; turn < 50; ++turn) assert(Sheet(f.bytes.data(), 0x400).Flatten(Town) == 6 && Sheet(f.bytes.data(), 0x400).Bend(Town) == 6);
    for (unsigned i = 0; i < 6 * 9; ++i) assert(Near(f.Get(Raw + i * 4), original.Get(Raw + i * 4), 0.03f)); // 繰り返しても、ずれは溜まらない
    f.Put(Stream + 0x1C, 0x1F012340);
    unsigned streams = 0;
    Sheet(f.bytes.data(), 0x400).EachStream([&](std::uint32_t raw, std::uint32_t bytes, std::uint32_t copy) { ++streams; assert(raw == Raw && bytes == 6 * Stride && copy == 0x1F012340); });
    assert(streams == 1);
    TestMatrices();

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
