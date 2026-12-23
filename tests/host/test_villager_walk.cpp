// 住民を決めたマスへ歩かせる手順（game/villager_walk）。ゲームは、一直線の道を 1 マス 3 フレームで歩く代役。
#include "game/villager_walk.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::villager;
using State = Walk::State;
namespace {
struct World {
    Cell here{2, 5}, to{}, stepping{};
    bool moving = false, busy = false, road = true;
    int left = 0;       // 今の 1 マスの残り
    int blocked_x = -1; // 入れないマス
    int stops = 0, paths = 0, keeps = 0;
} w;
const WalkPort port{
    [] { return w.moving; },
    [] { ++w.stops; w.moving = false; w.left = 0; },
    [] { return w.left == 0; },
    [] { ++w.keeps; assert(!(w.stepping == w.to)); }, // 最後のマスへは、続ける印を立てず、ゲームに減速させる
    [] { return w.busy; },
    [](Cell to) { ++w.paths; w.to = to; return w.road; },
    [] { return w.here; },
    [](Cell &to) { if (w.here == w.to) return false; to = {w.here.x + (w.to.x > w.here.x ? 1 : -1), w.here.y}; return true; },
    [](Cell to) { if (to.x == w.blocked_x) return false; w.stepping = to; w.left = 3; w.moving = true; return true; },
};
State Run(Walk &walk, int frames) {
    for (int i = 0; i < frames && walk.Busy(); ++i) {
        walk.Step(port);
        if (w.left && --w.left == 0) w.here = w.stepping;
    }
    return walk.Get();
}
} // namespace
int main() {
    Walk walk;
    assert(walk.Step(port) == State::Idle && !w.stops);
    // 歩いている途中から始めても、まず止めてから道を引く。着いたら止める。
    w.moving = true; w.left = 2;
    walk.Begin({6, 5});
    assert(Run(walk, 100) == State::Arrived && w.here == (Cell{6, 5}) && w.paths == 1 && !w.moving && w.keeps > 0);
    // もう着いている。
    w = {}; walk.Begin({2, 5});
    assert(Run(walk, 10) == State::Arrived && w.paths == 0);
    // 順番待ちは「道が無い」にしない。
    w = {}; w.busy = true; walk.Begin({3, 5});
    assert(Run(walk, 50) == State::Path && w.paths == 0);
    w.busy = false;
    assert(Run(walk, 50) == State::Arrived);
    w = {}; w.road = false; walk.Begin({3, 5});
    assert(Run(walk, 50) == State::NoPath && w.paths == 1);
    // ふさがったら待って引き直す。空けば着き、空かなければ諦める。
    w = {}; w.blocked_x = 4; walk.Begin({6, 5});
    assert(Run(walk, 60) == State::Path && w.here.x == 3);
    w.blocked_x = -1;
    assert(Run(walk, 100) == State::Arrived && w.paths >= 2);
    w = {}; w.blocked_x = 3; walk.Begin({6, 5});
    assert(Run(walk, 5000) == State::Stuck && !walk.Busy() && !w.moving);
    // 取りやめ。
    w = {}; walk.Begin({6, 5}); Run(walk, 3); walk.Cancel();
    assert(walk.Get() == State::Idle);
    std::puts("villager walk: ok");
}
