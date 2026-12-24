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
    assert(Cautions(inner, 1, 0x35, kind, false) == NoCaution && Cautions(inner, 1, 0x35, kind, true) == Building);
    assert(Cautions(At(0, 3), 0x9B, 0x9A, kind, false) == Passage && Cautions(At(0, 3), 0x9A, 0xA5, kind, false) == Passage);
    assert(Cautions(At(0, 3), 0x9B, 0xA5, kind, false) == NoCaution); // 通り道どうし
    assert(Cautions(SideCell, 0x9A, 0xAC, kind, false) == SeaSide && Cautions(SideCell, 0x9A, 0x9C, kind, false) == NoCaution);
    assert(Cautions(At(0, 2), 0x9A, 0xAC, kind, false) == NoCaution);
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
} // namespace
int main() {
    TestSwap(); TestNames(); TestCautions(); TestMemory(); TestBackup();
    std::puts("terrain OK");
}
