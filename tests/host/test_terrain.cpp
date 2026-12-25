// 村の区画を替える決まりと、書く時機。
#include "game/terrain_rules.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace gohan::game;
using namespace gohan::game::terrain;
namespace {
struct World {
    switch_watch::Sample s{};
    std::string calls;
    bool leaves = true, writes = true;
    Map written{};
    World() { s[switch_watch::Requested] = 0xFFFF; s[switch_watch::Scene] = s[switch_watch::Making] = s[switch_watch::Actor] = 1; }
};
struct Game {
    World *w = nullptr;
    bool Read(switch_watch::Sample &out) { out = w->s; return true; }
    bool Leave() { w->calls += 'L'; return w->leaves; }
    bool Write(const Map &m) { w->calls += 'W'; w->written = m; return w->writes; }
};
void TestSwap() {
    World w;
    Map map{};
    map[24] = 0x35;
    Swap<Game> s{Game{&w}};
    assert(s.Step() == Event::None && s.Start(map) && s.Busy() && !s.Start(map));
    w.s[switch_watch::Requested] = 1;
    for (int i = 0; i < 30; ++i) assert(s.Step() == Event::None);
    assert(w.calls == "L"); // 古い部屋がある間は書かない
    w.s[switch_watch::Scene] = w.s[switch_watch::Making] = w.s[switch_watch::Actor] = 0;
    assert(s.Step() == Event::Done && w.calls == "LW" && w.written == map && !s.Busy());
    for (int i = 0; i < 5; ++i) assert(s.Step() == Event::None);
    assert(w.calls == "LW"); // 1 回だけ
    { // 時機を逃したら書かない
        World late;
        Swap<Game> t{Game{&late}};
        assert(t.Start(map));
        assert(t.Step() == Event::Cancelled && late.calls == "L" && !t.Busy()); // 要求がもう無い
    }
    { // 移動を断られた・書けない・終わらない
        World no;
        no.leaves = false;
        Swap<Game> t{Game{&no}};
        assert(!t.Start(map) && !t.Busy());
        no.leaves = true;
        no.writes = false;
        assert(t.Start(map));
        no.s[switch_watch::Requested] = 1;
        for (int i = 0; i < 1800; ++i) assert(t.Step() == Event::None);
        assert(t.Step() == Event::Cancelled && no.calls == "LL");
        assert(t.Start(map));
        no.s[switch_watch::Scene] = no.s[switch_watch::Making] = no.s[switch_watch::Actor] = 0;
        assert(t.Step() == Event::Cancelled);
    }
}
void TestNames() {
    for (const char *ok : {"grd_F_0", "grd_Re_P_1", "grd_Ms_R_1", "grd_Ee_A_0", "grd_En_M_0", "grd_Os_0"}) assert(ForTown(ok));
    for (const char *no : {"grd_In_0", "grd_Dtn_nw_0", "grd_Ex_c_0", "grd_Camp_0", "grd_O_demo_0", "", "x"}) assert(!ForTown(no));
    assert(!ForTown(nullptr));
}
void TestCautions() {
    const auto kind = [](std::uint16_t n) { return std::uint8_t(n >= 0x9A && n < 0xA9 ? 14 : 8); };
    const unsigned inner = At(3, 3);
    assert(Cautions(inner, 1, 0x35, kind) == NoCaution);
    assert(Cautions(At(0, 3), 0x9B, 0x9A, kind) == Passage && Cautions(At(0, 3), 0x9A, 0xA5, kind) == Passage);
    assert(Cautions(At(0, 3), 0x9B, 0xA5, kind) == NoCaution); // 通り道どうし
    assert(Cautions(SideCell, 0x9A, 0xAC, kind) == SeaSide && Cautions(SideCell, 0x9A, 0x9C, kind) == NoCaution);
    assert(Cautions(At(0, 2), 0x9A, 0xAC, kind) == NoCaution);
}
void TestMemory() {
    std::array<std::uint32_t, Cells> sizes;
    sizes.fill(7680);
    assert(Needed(sizes) == Cells * (7680 + PerModel) && Needed(sizes) < ModelMemory);
    sizes.fill(83968);
    assert(Needed(sizes) > ModelMemory);
    sizes.fill(1);
    assert(Needed(sizes) == Cells * (128 + PerModel));
}
void TestBackup() {
    Backup b;
    b.town.fill(7);
    b.map.fill(0x108);
    auto other = b.town;
    assert(Usable(b, b.town));
    other[19] = 8;
    assert(!Usable(b, other)); // 別の村
    b.map[41] = Numbers;
    assert(!Usable(b, b.town));
    b.map[41] = 0;
    b.mark = 0;
    assert(!Usable(b, b.town));
}
struct Field {
    std::string calls;
    bool alive = true, leaving = false, writes = true;
    unsigned fits = 99;
    CellState state = CellState::Ready;
    std::string order;
};
struct LiveGame {
    Field *f = nullptr;
    using CellList = std::span<const std::uint8_t>;
    bool Alive() { return f->alive; }
    bool Leaving() { return f->leaving; }
    void Hide(CellList c) { f->calls += 'H'; f->calls += char('0' + c.size()); }
    void Show(CellList) { f->calls += 'S'; }
    bool Write(const Map &) { f->calls += 'W'; return f->writes; }
    void Destroy(CellList) { f->calls += 'D'; }
    bool Fits(std::uint32_t) { return f->fits && f->fits--; }
    void Allow(unsigned cell) { f->calls += 'A'; f->order += char('a' + cell); }
    CellState State(unsigned) { return f->state; }
    void Finish(CellList) { f->calls += 'F'; }
    void Forget() { f->calls += '.'; }
};
LiveEvent Run(LiveSwap<LiveGame> &live, int most = 2000) {
    for (int i = 0; i < most; ++i) if (const auto e = live.Step(); e != LiveEvent::None) return e;
    return LiveEvent::None;
}
void TestLive() {
    Map now{}, map{};
    std::array<std::uint32_t, Cells> sizes{};
    map[1] = 5; map[2] = 6; map[3] = 7;
    sizes[1] = 100; sizes[2] = 300; sizes[3] = 100;
    { // 大きい物から 1 つずつ。待ってから書く
        Field f;
        LiveSwap<LiveGame> live{LiveGame{&f}};
        assert(live.Step() == LiveEvent::None && !live.Start(now, now, sizes) && !live.Busy() && f.calls.empty());
        assert(live.Start(now, map, sizes) && live.Busy() && !live.Start(now, map, sizes) && f.calls == "H3");
        for (unsigned i = 1; i < LiveSwap<LiveGame>::RetireFrames; ++i) assert(live.Step() == LiveEvent::None && f.calls == "H3");
        assert(live.Step() == LiveEvent::None && f.calls == "H3WDA");
        assert(Run(live) == LiveEvent::Done && f.calls == "H3WDAAAF." && f.order == "cbd" && !live.Busy());
    }
    { // 書く前の中止は元に戻す
        Field f;
        LiveSwap<LiveGame> live{LiveGame{&f}};
        live.Start(now, map, sizes);
        f.leaving = true;
        assert(Run(live) == LiveEvent::Cancelled && f.calls == "H3S.");
        f = {};
        f.writes = false;
        live.Start(now, map, sizes);
        assert(Run(live) == LiveEvent::Cancelled && f.calls == "H3WS.");
        f = {};
        live.Start(now, map, sizes);
        f.alive = false; // 部屋が無いので、戻す物も無い
        assert(Run(live) == LiveEvent::Cancelled && f.calls == "H3.");
    }
    { // 書いた後に続けられない: 止めたまま（Forget しない）、読み直しへ
        Field f;
        f.fits = 1;
        LiveSwap<LiveGame> live{LiveGame{&f}};
        live.Start(now, map, sizes);
        assert(Run(live) == LiveEvent::NeedsReload && f.calls == "H3WDA" && !live.Busy());
        f = {};
        f.state = CellState::Failed;
        live.Start(now, map, sizes);
        assert(Run(live) == LiveEvent::NeedsReload && f.calls == "H3WDA");
        f = {};
        f.state = CellState::Waiting;
        live.Start(now, map, sizes);
        assert(Run(live) == LiveEvent::NeedsReload);
        f = {};
        f.state = CellState::Waiting;
        live.Start(now, map, sizes);
        assert(Run(live, 50) == LiveEvent::None);
        f.alive = false; // 書いた後に部屋を出た
        assert(Run(live) == LiveEvent::Done && f.calls == "H3WDA.");
    }
}
void TestStand() {
    Tile out{};
    const auto any = [](Tile) { return true; };
    assert(NearestTile({40, 40}, any, out) && out.x == 40 && out.y == 40);
    assert(!NearestTile({40, 40}, [](Tile) { return false; }, out));
    // 外周にいる・外周だけが立てる
    assert(NearestTile({3, 40}, any, out) && out.x == 16 && out.y == 40);
    assert(!NearestTile({20, 20}, [](Tile t) { return t.x < 16 || t.y >= 80; }, out));
    // どの形でも、全部を調べた答えと同じ近さになる
    for (unsigned seed = 1; seed < 40; ++seed) {
        const auto open = [&](Tile t) { return (unsigned(t.x) * 73856093u ^ unsigned(t.y) * 19349663u ^ seed * 83492791u) % 97 == 0; };
        const Tile here{int(16 + seed * 2), int(16 + seed)};
        int best = -1;
        for (int y = 16; y < 80; ++y) for (int x = 16; x < 96; ++x) {
            const int far = (x - here.x) * (x - here.x) + (y - here.y) * (y - here.y);
            if (open({x, y}) && (best < 0 || far < best)) best = far;
        }
        assert(NearestTile(here, open, out) && open(out) && (out.x - here.x) * (out.x - here.x) + (out.y - here.y) * (out.y - here.y) == best);
    }
}
void TestHeight() {
    std::array<std::uint8_t, TileBytes * TilesPerAcre * TilesPerAcre> a{}, b{};
    assert(SameHeight(a.data(), b.data(), 15, 15));
    const unsigned at = TileBytes * (3 + TilesPerAcre * 2);
    b[at + 6] = 0xE0; // 高さでない部分
    b[at + 8] = 9;    // 地面の種類
    assert(SameHeight(a.data(), b.data(), 3, 2));
    b[at + 6] = 1;
    assert(!SameHeight(a.data(), b.data(), 3, 2) && SameHeight(a.data(), b.data(), 4, 2));
}
} // namespace
int main() {
    TestLive(); TestStand(); TestHeight(); TestSwap(); TestNames(); TestCautions(); TestMemory(); TestBackup();
    std::puts("terrain OK");
}
