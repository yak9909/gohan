// 住民に木を切らせる手順（game/villager_chop）。動作は 3 フレームで済み、当たるコマは 1 フレーム後に来る代役。
#include "game/villager_chop.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace gohan::game::villager;
using State = Chop::State;
namespace {
enum class Act { None, Walk, Hold, Face, Swing, Hit };
struct World {
    Cell here{5, 5}, to{}, stepping{};
    Cell trees[2] = {{8, 5}, {5, 9}};
    unsigned count = 2;
    int life[2] = {3, 3}, left = 0;
    Act act = Act::None;
    bool axe = false, markers = true, miss = false, road = true, far_only = false, stuck_hold = false;
    int strikes = 0, hits = 0, holds = 0;
    bool living_only = false; // 倒れた木は一覧に出さない
} w;
void Start(Act act) { w.act = act; w.left = 3; }
bool Done(Act act) { return w.act == act && w.left == 0; }
unsigned Index(Cell tree) { return tree == w.trees[0] ? 0 : 1; }
const WalkPort walk{
    [] { return w.act != Act::None; },
    [] { w.act = Act::None; w.left = 0; },
    [] { return w.left == 0; },
    [] {},
    [] { return false; },
    [](Cell to) { assert(w.axe); w.to = to; return w.road; }, // 持ち替えてから歩く
    [] { return w.here; },
    [](Cell &to) {
        if (w.here == w.to) return false;
        to = w.here;
        if (to.x != w.to.x) to.x += w.to.x > to.x ? 1 : -1; else to.y += w.to.y > to.y ? 1 : -1;
        return true;
    },
    [](Cell to) { w.stepping = to; Start(Act::Walk); },
    [](Cell) { return w.road; },
    [](Cell) { return false; },
    [](Cell) { return false; },
    [](Cell) { return float(w.left); },
    [] { return 20u; },
};
const ChopPort port{
    walk,
    [](Cell *out, unsigned max) { assert(max >= w.count); unsigned n = 0; for (unsigned i = 0; i < w.count; ++i) if (!w.living_only || w.life[i] > 0) out[n++] = w.trees[i]; return n; },
    [](Cell tree) { return w.life[Index(tree)] > 0; },
    [](Cell, Cell tree) { return !w.far_only || Index(tree) == 1; },
    [](bool axe) { ++w.holds; w.axe = axe; Start(Act::Hold); },
    [] { return !w.stuck_hold && Done(Act::Hold); },
    [](Cell tree) {
        const int dx = tree.x - w.here.x, dy = tree.y - w.here.y;
        assert(dx * dx + dy * dy == 1); // 隣に立っている
        Start(Act::Face);
    },
    [] { return Done(Act::Face); },
    [] { assert(w.axe); Start(Act::Swing); },
    [] { assert(Done(Act::Swing)); ++w.hits; Start(Act::Hit); },
    [] { return Done(Act::Swing) || Done(Act::Hit); },
    [] { return w.markers && w.act == Act::Hit && w.left == 1; },
    [](Cell tree) {
        assert(w.act == Act::Hit && ++w.strikes == w.hits); // 1 振りに 1 打
        if (w.miss) return Strike::Missed;
        return --w.life[Index(tree)] ? Strike::Hit : Strike::Felled;
    },
};
State Run(Chop &chop, int frames) {
    for (int i = 0; i < frames && chop.Busy(); ++i) {
        chop.Step(port);
        if (w.left && --w.left == 0 && w.act == Act::Walk) w.here = w.stepping;
    }
    return chop.Get();
}
} // namespace
int main() {
    Chop chop;
    assert(chop.Step(port) == State::Idle && !w.holds);
    // 近い木を、倒れるまで打つ。終わったら元の持ち物に戻す。
    for (const bool markers : {true, false}) { // 当たるコマを見逃しても打つ
        w = {}; w.markers = markers; chop.Begin();
        assert(Run(chop, 1000) == State::Felled && w.strikes == 3 && w.life[0] == 0 && w.life[1] == 3 && !w.axe && w.holds == 2);
    }
    // 木が無ければ持ち替えない。
    w = {}; w.count = 0; chop.Begin();
    assert(Run(chop, 10) == State::NoTree && !w.holds);
    // 立てない木は飛ばして次へ。どこへも行けなければ諦めて戻す。
    w = {}; w.far_only = true; chop.Begin();
    assert(Run(chop, 1000) == State::Felled && w.life[1] == 0 && w.life[0] == 3);
    w = {}; w.road = false; chop.Begin();
    assert(Run(chop, 1000) == State::NoPath && !w.axe && !w.strikes);
    // 打てない時も、途中で木が消えた時も、終わる。
    w = {}; w.miss = true; chop.Begin();
    assert(Run(chop, 2000) == State::Failed && !w.axe && w.strikes == int(Chop::SwingLimit));
    w = {}; chop.Begin();
    while (w.strikes < 1) Run(chop, 1);
    w.life[0] = 0;
    assert(Run(chop, 1000) == State::Failed && !w.axe && w.strikes == 1);
    // 持ち替えが済まない時は、待ち続けない。
    w = {}; w.stuck_hold = true; chop.Begin();
    assert(Run(chop, 2000) == State::Failed && !w.strikes);
    w = {}; chop.Begin(); Run(chop, 5); chop.Cancel();
    assert(chop.Get() == State::Idle);
    // 続ける時は、持ち替えたまま次の木へ行き、切れる木が無くなったら終わる。
    w = {}; w.living_only = true; chop.Begin(true);
    assert(Run(chop, 2000) == State::Felled && chop.Count() == 2 && w.life[0] == 0 && w.life[1] == 0 && w.holds == 2 && !w.axe);
    // 今の木で終わらせる。
    w = {}; w.living_only = true; chop.Begin(true);
    while (w.strikes < 1) Run(chop, 1);
    chop.EndRepeat();
    assert(Run(chop, 1000) == State::Felled && chop.Count() == 1 && w.life[1] == 3 && !w.axe);
    // すぐやめる時も、持ち替えていたら必ず戻す。
    w = {}; chop.Begin(true); chop.Stop();
    assert(Run(chop, 10) == State::Stopped && !w.holds);
    w = {}; chop.Begin(true);
    while (w.strikes < 1) Run(chop, 1);
    chop.Stop();
    assert(Run(chop, 100) == State::Stopped && !w.axe && w.holds == 2 && w.strikes == 1);
    // 切りに行く木と立つマスは、ほかの住民に使わせない。終わったら返す。
    w = {}; chop.Begin();
    assert(!chop.Claims({8, 5}));
    Run(chop, 6);
    assert(chop.Claims({8, 5}) && !chop.Claims({5, 9}) && chop.Claims({8, 6}));
    Run(chop, 1000);
    assert(!chop.Claims({8, 5}));
    std::puts("villager chop: ok");
}
