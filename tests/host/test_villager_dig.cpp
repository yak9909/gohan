// 住民に掘り起こさせる手順（game/villager_dig）。動作は 4 フレームで済み、掘れるコマは終わりの 2 フレーム前に来る代役。
#include "game/villager_dig.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace gohan::game::villager;
using State = Dig::State;
namespace {
enum class Act { None, Walk, Hold, Face, Swing, Dig, Stow };
struct World {
    Cell here{5, 5}, to{}, stepping{};
    Cell spots[2] = {{8, 5}, {5, 9}};
    bool there[2] = {true, true}, buried[2] = {false, true};
    unsigned count = 2;
    Act act = Act::None;
    int left = 0;
    bool scoop = false, markers = true, miss = false, road = true, far_only = false, stuck_hold = false;
    int holds = 0, digs = 0, ups = 0, shows = 0, carries = 0, stows = 0, stowing = 0, effects = 0, rest = 0;
    bool buried_motion = false;
} w;
void Start(Act act) { w.act = act; w.left = 4; }
bool Done(Act act) { return w.act == act && w.left == 0; }
unsigned Index(Cell cell) { return cell == w.spots[0] ? 0 : 1; }
const WalkPort walk{
    [] { return w.act != Act::None; },
    [] { w.act = Act::None; w.left = 0; },
    [] { return w.left == 0; },
    [] {},
    [] { return false; },
    [](Cell to) { assert(w.scoop); w.to = to; return w.road; },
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
const DigPort port{
    walk,
    [](Cell *out, unsigned) { unsigned n = 0; for (unsigned i = 0; i < w.count; ++i) if (w.there[i]) out[n++] = w.spots[i]; return n; },
    [](Cell cell) { return w.there[Index(cell)]; },
    [](Cell cell) { return w.buried[Index(cell)]; },
    [](Cell, Cell cell) { return !w.far_only || Index(cell) == 1; },
    [](bool scoop) { ++w.holds; w.scoop = scoop; Start(Act::Hold); },
    [] { return !w.stuck_hold && Done(Act::Hold); },
    [](Cell cell) { assert(Distance(cell, w.here) == 1); Start(Act::Face); },
    [] { return Done(Act::Face); },
    [] { assert(w.scoop); Start(Act::Swing); },
    [](bool buried) { assert(Done(Act::Swing)); w.buried_motion = buried; ++w.digs; Start(Act::Dig); },
    [](Cell, bool buried) { assert(buried == w.buried_motion); ++w.effects; },
    [] { return Done(Act::Swing) || Done(Act::Dig) || Done(Act::Stow); },
    [](bool buried) { return w.markers && w.act == Act::Dig && w.left == (buried ? 3 : 4); },
    [] { return w.markers && w.act == Act::Dig && w.left == 1; },
    [](Cell cell) {
        assert(w.act == Act::Dig);
        ++w.ups;
        if (w.miss) return Dug::Missed;
        w.there[Index(cell)] = false;
        return w.buried[Index(cell)] ? Dug::Found : Dug::Gone;
    },
    [] { assert(!w.shows); ++w.carries; },
    [] { ++w.shows; },
    [] { ++w.stows; Start(Act::Stow); },
    [](unsigned frame) { assert(frame == unsigned(++w.stowing)); },
};
State Run(Dig &dig, int frames) {
    for (int i = 0; i < frames && dig.Busy(); ++i) {
        dig.Step(port);
        w.rest += dig.Get() == State::Rest;
        if (w.left && --w.left == 0 && w.act == Act::Walk) w.here = w.stepping;
    }
    return dig.Get();
}
} // namespace
int main() {
    Dig dig;
    assert(dig.Step(port) == State::Idle && !w.holds);
    for (const bool markers : {true, false}) { // コマを見逃しても、1 回だけ掘る
        // 埋まっていない物: 掘って終わり。
        w = {}; w.markers = markers; dig.Begin();
        assert(Run(dig, 1000) == State::Done && !w.there[0] && w.there[1] && w.ups == 1 && w.digs == 1 && !w.shows && !w.carries && w.rest == int(Dig::RestFrames) && !w.stows && !w.scoop && w.holds == 2 && w.effects > 0);
        // 埋まっていた品: 掲げて、3 秒見せて、しまう。
        w = {}; w.markers = markers; w.there[0] = false; dig.Begin();
        assert(Run(dig, 1000) == State::Done && !w.there[1] && w.buried_motion && w.stows == 1 && w.stowing > 0 && w.rest == int(Dig::RestFrames) && !w.scoop);
        assert((w.carries > 0) == markers); // 手へ移る前は、スコップの先に見える
        assert(w.shows >= int(Dig::ShowFrames) - 1 && w.shows <= int(Dig::ShowFrames) + 3);
    }
    // 何も無ければ持ち替えない。
    w = {}; w.count = 0; dig.Begin();
    assert(Run(dig, 10) == State::NoTarget && !w.holds);
    // 立てない所は飛ばす。どこへも行けなければ諦めて戻す。
    w = {}; w.far_only = true; dig.Begin();
    assert(Run(dig, 1000) == State::Done && w.there[0] && !w.there[1]);
    w = {}; w.road = false; dig.Begin();
    assert(Run(dig, 1000) == State::NoPath && !w.scoop && !w.digs);
    // 掘れなかった時・持ち替えが済まない時も、必ず戻す。
    w = {}; w.miss = true; dig.Begin();
    assert(Run(dig, 1000) == State::Failed && !w.scoop && w.ups == 1);
    w = {}; w.stuck_hold = true; dig.Begin();
    assert(Run(dig, 2000) == State::Failed && !w.scoop && !w.digs);
    // 着く前に誰かが掘ったら、次の物へ。
    w = {}; dig.Begin(); Run(dig, 7); w.there[0] = false;
    assert(Run(dig, 1000) == State::Done && !w.there[1] && w.ups == 1);
    // 掘る所と立つ所は、ほかの住民に使わせない。
    w = {}; dig.Begin(); assert(!dig.Claims({8, 5}));
    Run(dig, 7); assert(dig.Claims({8, 5}) && dig.Claims({7, 5}) && !dig.Claims({5, 9}));
    Run(dig, 1000); assert(!dig.Claims({8, 5}));
    // 物を決めてもらう形: 待つ間は動かず、行けなかった物は返して、次を決めてもらう。
    static int asked, given_up;
    static DigPort shared = port;
    shared.next = [](Cell &target) {
        if (++asked < 5) return Next::Waiting;
        if (given_up == 2) return Next::None;
        target = w.spots[given_up];
        return Next::Found;
    };
    shared.give_up = [](Cell cell) { assert(cell == w.spots[given_up]); ++given_up; };
    const auto run = [&] {
        for (int i = 0; i < 1000 && dig.Busy(); ++i) { dig.Step(shared); if (w.left && --w.left == 0 && w.act == Act::Walk) w.here = w.stepping; }
        return dig.Get();
    };
    w = {}; w.far_only = true; asked = given_up = 0; dig.Begin();
    assert(run() == State::Done && given_up == 1 && w.there[0] && !w.there[1] && asked >= 6);
    w = {}; w.road = false; asked = given_up = 0; dig.Begin();
    assert(run() == State::NoPath && given_up == 2 && !w.scoop);
    std::puts("villager dig: ok");
}
