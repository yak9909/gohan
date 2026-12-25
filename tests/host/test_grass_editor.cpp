// 草エディター: 表の並び・ブラシ・重ね塗り・元に戻す・見る所・触れる所・区画の絵。
#include "features/grass/canvas.hpp"
#include "game/grass_board.hpp"
#include "game/grass_town.hpp"
#include "grass_layout.hpp"
#include <cassert>
#include <cstdio>
#include <set>
using namespace gohan;
namespace grass = game::grass;
using features::grass::Canvas;
using features::grass::CellAt;
using features::grass::Window;
using grass::Part;

static std::uint8_t At(Canvas &c, int x, int z) { return c.Now()[std::size_t(grass::Index(x, z))]; }

static void TestOrder() {
    std::set<int> seen;
    for (int z = 0; z < grass::Side; ++z) for (int x = 0; x < grass::Side; ++x) seen.insert(grass::Index(x, z));
    assert(seen.size() == std::size_t(grass::Bytes) && *seen.begin() == 0 && *seen.rbegin() == grass::Bytes - 1);
    assert(grass::Index(1, 0) == 1 && grass::Index(0, 1) == 2 && grass::Index(2, 0) == 4 && grass::Index(7, 7) == 63 && grass::Index(8, 0) == 64 && grass::Index(0, 8) == 1024);
}
static void TestBrush() {
    const auto count = [](int n) { int k = 0; for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) k += grass::InBrush(n, i, j); return k; };
    assert(count(1) == 1 && count(2) == 4 && count(3) == 9 && count(4) == 12 && count(5) == 21);
    for (int n = 1; n < grass::MaxBrush; ++n) assert(count(n) < count(n + 1));
    for (int n = 1; n <= grass::MaxBrush; ++n) for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) assert(grass::InBrush(n, i, j) == grass::InBrush(n, n - 1 - i, j) && grass::InBrush(n, i, j) == grass::InBrush(n, j, i));
}
static void TestCanvas() {
    const auto made = std::make_unique<Canvas>();
    auto &c = *made;
    c.Now().fill(100);
    c.Most().fill(255);
    c.Most()[std::size_t(grass::Index(20, 20))] = 0;   // 生えない
    c.Most()[std::size_t(grass::Index(21, 20))] = 120; // 上限が低い
    c.Now()[std::size_t(grass::Index(22, 20))] = 200;
    c.Most()[std::size_t(grass::Index(22, 20))] = 150; // もう上限を超えている
    c.Begin();
    assert(!c.Changed() && !c.Undo() && !c.UndoAll());
    // 1 筆の中では、同じマスを何度通っても 1 回分
    c.Press();
    c.Draw({10, 10}, {14, 10}, 3, 64);
    c.Draw({14, 10}, {10, 10}, 3, 64);
    assert(At(c, 12, 10) == 164 && At(c, 9, 9) == 164 && At(c, 15, 11) == 164 && At(c, 16, 10) == 100 && At(c, 12, 12) == 100 && c.Changed() && !c.Undo());
    assert(c.Release());
    // もう 1 筆で足される。255 で止まる
    for (const int expected : {228, 255}) { c.Press(); c.Draw({12, 10}, {12, 10}, 1, 64); c.Release(); assert(At(c, 12, 10) == expected); }
    c.Press(); c.Draw({12, 10}, {12, 10}, 1, 64); assert(!c.Release()); // 変わらない筆は覚えない
    // けすは引く。0 で止まる
    for (const int expected : {55, 0}) { c.Press(); c.Draw({12, 10}, {12, 10}, 1, -200); c.Release(); assert(At(c, 12, 10) == expected); }
    for (const int expected : {55, 255, 228, 164, 100}) { assert(c.Undo()); assert(At(c, 12, 10) == expected); }
    assert(!c.Changed() && !c.Undo());
    // 地面の上限: 生えないマスは飛ばし、上限までで止まり、超えている所は下げない
    c.Press(); c.Draw({20, 20}, {22, 20}, 1, 64); c.Release();
    assert(At(c, 20, 20) == 100 && At(c, 21, 20) == 120 && At(c, 22, 20) == 200);
    c.Press(); c.Draw({22, 20}, {22, 20}, 1, -10); c.Release();
    assert(At(c, 22, 20) == 190);
    // 斜めに速く動かしても、途切れない。村の外は描かない
    c.Press(); c.Draw({30, 30}, {50, 37}, 1, 5); c.Release();
    for (int x = 30; x <= 50; ++x) { int hit = 0; for (int z = 30; z <= 37; ++z) hit += At(c, x, z) == 105; assert(hit == 1); }
    c.Press(); c.Draw({111, 95}, {111, 95}, 5, 5); c.Release();
    assert(At(c, 111, 95) == 105 && At(c, 112, 95) == 100 && At(c, 111, 96) == 100);
    // 反映した後は「変わっていない」。戻すと、また変わった事になる
    c.Kept();
    assert(!c.Changed() && c.Undo() && c.Changed() && c.UndoAll() && At(c, 21, 20) == 100 && c.Changed() && !c.Undo());
    // 覚える数を超えたら古い筆から忘れる
    c.Now().fill(0); c.Begin();
    int strokes = 0;
    for (; strokes < 12; ++strokes) { c.Press(); for (int z = 0; z < grass::TownHeight; z += 8) c.Draw({0, z}, {111, z}, 15, 10); c.Release(); }
    int undone = 0;
    while (c.Undo()) ++undone;
    assert(undone >= 1 && undone < strokes);
}
static void TestWindow() {
    Window w;
    w.Begin();
    w.Follow(52.5f, 47.5f);
    assert(w.Pixels() == 4 && w.Left() == 210 - 112 && w.Top() == 190 - 96);
    // ×1 は村全体。動かない
    assert(w.Zoom(-1) && !w.Zoom(-1) && w.Pixels() == 2 && w.Left() == 0 && w.Top() == 0 && !w.Push(5, 5));
    assert(w.Zoom(1) && w.Zoom(1) && !w.Zoom(1) && w.Pixels() == 8 && w.Left() == 420 - 112);
    // 十字のずれは、歩いても・拡大縮小しても残る
    assert(w.Push(80, -40) && w.Left() == 420 - 112 + 80 && w.Top() == 380 - 96 - 40);
    w.Follow(53.5f, 47.5f);
    assert(w.Left() == 428 - 112 + 80);
    w.Zoom(-1);
    assert(w.Left() == 214 - 112 + 40);
    w.Zoom(1);
    assert(w.Home() && !w.Home() && w.Left() == 428 - 112);
    // 端で止まり、押し続けた分は溜まらない
    for (int i = 0; i < 1000; ++i) w.Push(-5, 0);
    assert(w.Left() == 0 && !w.Push(-5, 0) && w.Push(5, 0) && w.Left() == 5);
    // 村の端にいる時は、見る所が端で止まる。そこから内側へはすぐ動く
    w.Home(); w.Follow(0, 0);
    assert(w.Left() == 0 && w.Top() == 0 && w.Push(8, 0) && w.Left() == 8 && w.Top() == 0);
    w.Home(); w.Follow(200, 200);
    assert(w.Left() == 112 * 8 - 224 && w.Top() == 96 * 8 - 192);
    const auto cell = CellAt(223, 191, w.Left(), w.Top(), 8);
    assert(cell.x == 111 && cell.z == 95);
}
static void TestTouch() {
    using namespace grass::layout;
    for (unsigned i = 0; i < std::size(Buttons); ++i) {
        const auto &b = Buttons[i];
        assert(grass::HitTest(b.x, b.y, false) == Part(i) && grass::HitTest(b.x + b.w - 1, b.y + b.h - 1, false) == Part(i));
        assert(grass::HitTest(b.x + b.w / 2, b.y + b.h / 2, true) != Part(i)); // 確認の窓の間は触れない
    }
    assert(grass::HitTest(MapX, MapY, false) == Part::Map && grass::HitTest(MapX + MapW - 1, MapY + 100, false) == Part::Map && grass::HitTest(MapX + MapW, MapY + 100, false) == Part::None);
    assert(grass::HitTest(BarX - BarHalf - 13, BarY, false) == Part::Less && grass::HitTest(BarX + BarHalf + 13, BarY, false) == Part::More && grass::HitTest(BarX, BarY, false) == Part::Rail);
    assert(grass::HitTest(97, 145, true) == Part::AskNo && grass::HitTest(223, 145, true) == Part::AskYes && grass::HitTest(160, 60, true) == Part::None);
    int last = 0;
    for (int x = 0; x < 320; ++x) {
        const int v = grass::OpacityAt(float(x));
        assert(v >= grass::OpacityStep && v <= 100 && v % grass::OpacityStep == 0 && v >= last && v - last <= grass::OpacityStep);
        last = v;
    }
    assert(last == 100);
    for (int v = grass::OpacityStep; v <= 100; v += grass::OpacityStep) assert(grass::OpacityAt(float(BarX) - grass::KnobAt(v)) == v);
}
static void TestPictures() {
    // 絵の後ろの見出しを読む（レイアウトの自作の絵で確かめる）
    grass::Picture p;
    const auto &own = grass::layout::Images[0];
    assert(grass::Parse({own.data, own.bytes}, p) && p.width == 8 && p.height == 8 && p.format == grass::Format::Rgba4 && p.data.size() == 128 && grass::Usable(p) && grass::GreyAt(p, 3, 3) == 255);
    assert(!grass::Parse({own.data, 20}, p) && !grass::Parse({own.data, own.bytes - 4}, p));
    p.format = grass::Format::L8;
    assert(!grass::Usable(p));
    std::vector<std::uint8_t> file(512 * 512, 7);
    // ETC1: 4 ビットの色 2 つ。左半分 = 赤 15、右半分 = 緑 15。明るさの段は 0 の 1 つ目（+2）
    const std::uint64_t split = std::uint64_t(0xF0) << 56 | std::uint64_t(0x0F) << 48;
    assert(grass::Etc1Grey(split, 0, 0) == grass::Grey(255, 2, 2) && grass::Etc1Grey(split, 3, 3) == grass::Grey(2, 255, 2));
    // 5 ビットと差。上下に分ける。下は赤だけ 1 段暗い。段 7 の 2 つ目を引く画素
    const std::uint64_t apart = std::uint64_t(16 << 3 | 7) << 56 | std::uint64_t(16 << 3) << 48 | std::uint64_t(16 << 3) << 40 | std::uint64_t(7 << 5 | 7 << 2 | 3) << 32;
    assert(grass::Etc1Grey(apart, 1, 0) == grass::Grey(132 + 47, 132 + 47, 132 + 47) && grass::Etc1Grey(apart, 1, 2) == grass::Grey(123 + 47, 132 + 47, 132 + 47));
    assert(grass::Etc1Grey(apart | 1ull << 4 | 1ull << 20, 1, 0) == 0);
    // 区画へ写す: 高さ 40 の絵も、区画いっぱいに伸びる
    for (const int height : {64, 40}) {
        std::vector<std::uint8_t> bytes(64 * 64 / 2);
        for (std::size_t i = 0; i < bytes.size(); i += 8) std::memcpy(&bytes[i], &split, 8);
        const grass::Picture acre{bytes, 64, height, grass::Format::Etc1};
        assert(grass::PutAcre(std::span(file).first(512 * 512), 6, 5, acre));
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x)
            assert(file[std::size_t(grass::Tiled(6 * 64 + x, 5 * 64 + y, 512))] == (x % 4 < 2 ? grass::Grey(255, 2, 2) : grass::Grey(2, 255, 2)));
    }
    assert(file[std::size_t(grass::Tiled(5 * 64 + 63, 5 * 64, 512))] == 7);
    std::vector<std::uint8_t> small(32 * 32 * 2, 0xFF);
    assert(grass::PutAcre(std::span(file).first(512 * 512), 0, 0, {small, 32, 32, grass::Format::Rgba4}) && file[0] == 255);
    assert(!grass::PutAcre(std::span(file).first(512 * 512), 0, 0, {std::span(small).first(100), 32, 32, grass::Format::Rgba4}));
}
int main() {
    TestOrder();
    TestBrush();
    TestCanvas();
    TestWindow();
    TestTouch();
    TestPictures();
    std::puts("grass editor: ok");
}
