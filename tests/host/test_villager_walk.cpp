// 住民を決めたマスへ歩かせる手順（game/villager_walk）。
// ゲームは、壁だけを避けた最短の道を渡し、1 マス 4 フレームで歩かせる代役。人には、正面から当たると進めない。
#include "game/villager_walk.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace gohan::game::villager;
using State = Walk::State;
namespace {
constexpr int StepFrames = 4;
struct Body {
    Walk walk;
    Cell here, stepping;
    int left = 0; // 今の 1 マスの残り
    bool moving = false;
    std::vector<Cell> route;
    std::size_t at = 0;
    int paths = 0, steps = 0, keeps = 0;
};
std::vector<std::string> map; // '#' は壁
std::vector<Body> bodies;
Body *me = nullptr;
std::vector<Cell> players;
bool busy = false, road = true;

bool Open(Cell c) { return c.y >= 0 && c.y < int(map.size()) && c.x >= 0 && c.x < int(map[0].size()) && map[c.y][c.x] != '#'; }
// 歩いている人は、今のマスと、向かっているマスをふさぐ。
bool Hits(const Body &other, Cell c) { return other.here == c || (other.moving && other.stepping == c); }
bool Shortest(Cell from, Cell to, std::vector<Cell> &out) {
    const int w = int(map[0].size()), h = int(map.size());
    std::vector<int> parent(w * h, -1);
    std::vector<Cell> queue{from};
    parent[from.y * w + from.x] = from.y * w + from.x;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        for (const Cell d : {Cell{1, 0}, Cell{-1, 0}, Cell{0, 1}, Cell{0, -1}}) {
            const Cell c{queue[i].x + d.x, queue[i].y + d.y};
            if (!Open(c) || parent[c.y * w + c.x] >= 0) continue;
            parent[c.y * w + c.x] = queue[i].y * w + queue[i].x;
            queue.push_back(c);
        }
    }
    if (!Open(to) || parent[to.y * w + to.x] < 0) return false;
    out.clear();
    for (Cell c = to; !(c == from);) { out.insert(out.begin(), c); const int p = parent[c.y * w + c.x]; c = {p % w, p / w}; }
    return true;
}
const WalkPort port{
    [] { return me->moving; },
    [] { me->moving = false; me->left = 0; },
    [] { return me->left == 0; },
    [] { ++me->keeps; },
    [] { return busy; },
    [](Cell to) { ++me->paths; me->at = 0; return road && Shortest(me->here, to, me->route); },
    [] { return me->here; },
    [](Cell &to) { if (me->at >= me->route.size()) return false; to = me->route[me->at++]; return true; },
    [](Cell to) { assert(std::abs(to.x - me->here.x) <= 1 && std::abs(to.y - me->here.y) <= 1); me->stepping = to; me->left = StepFrames; me->moving = true; },
    Open,
    [](Cell c) {
        for (const Cell p : players) if (p == c) return true;
        for (const auto &b : bodies) if (&b != me && !b.moving && b.here == c) return true; // 歩いている人は、当たるまで分からない
        return false;
    },
    [](Cell c) {
        for (const auto &b : bodies) if (&b != me && b.walk.Wants(c)) return true;
        return false;
    },
    [](Cell c) { return c == me->stepping && me->moving ? float(me->left) * 8 : 0.0f; },
    [] { return 6 + 8 * unsigned(me - bodies.data()); },
};
void Frame() {
    for (auto &b : bodies) { me = &b; b.walk.Step(port); }
    for (auto &b : bodies) {
        if (!b.moving || !b.left) continue;
        bool hit = false;
        for (const auto &other : bodies) hit = hit || (&other != &b && Hits(other, b.stepping));
        for (const Cell p : players) hit = hit || p == b.stepping;
        if (hit) continue; // 押しているだけで進まない
        if (--b.left == 0) { b.here = b.stepping; b.moving = false; ++b.steps; assert(Open(b.here)); }
    }
}
bool AnyBusy() { for (const auto &b : bodies) if (b.walk.Busy()) return true; return false; }
int Run(int limit) { int n = 0; while (AnyBusy() && n < limit) { Frame(); ++n; } return n; }
void Reset(std::vector<std::string> lines, std::vector<Cell> starts) {
    map = std::move(lines);
    bodies.clear();
    players.clear();
    busy = false; road = true;
    for (const Cell c : starts) { Body b; b.here = b.stepping = c; bodies.push_back(b); }
}
std::vector<std::string> Field(int w, int h) { return std::vector<std::string>(h, std::string(w, '.')); }
} // namespace
int main() {
    // 近い所へは、ゲームの経路の順番を待たずに歩き出す。最後のマスへは、続ける印を立てない。
    Reset(Field(30, 11), {{2, 5}});
    busy = true;
    bodies[0].moving = true; bodies[0].left = 2; bodies[0].stepping = {3, 5};
    bodies[0].walk.Begin({7, 5});
    assert(bodies[0].walk.Busy());
    assert(Run(200) < 40 && bodies[0].walk.Get() == State::Arrived && bodies[0].here == (Cell{7, 5}) && !bodies[0].paths && !bodies[0].moving);
    bodies[0].keeps = 0;
    bodies[0].walk.Begin({8, 5});
    Run(50);
    assert(bodies[0].walk.Get() == State::Arrived && !bodies[0].keeps);
    // 遠い所へは、ゲームの経路で。順番が来るまで待つ。
    Reset(Field(30, 11), {{2, 5}});
    busy = true;
    bodies[0].walk.Begin({25, 5});
    assert(Run(50) == 50 && !bodies[0].paths && !bodies[0].steps);
    busy = false;
    assert(Run(500) < 200 && bodies[0].walk.Get() == State::Arrived && bodies[0].here == (Cell{25, 5}) && bodies[0].paths == 1);
    // 道が無い。
    Reset(Field(30, 11), {{2, 5}});
    road = false;
    bodies[0].walk.Begin({25, 5});
    Run(100);
    assert(bodies[0].walk.Get() == State::NoPath && bodies[0].here == (Cell{2, 5}));
    // もう着いている。
    bodies[0].walk.Begin({2, 5});
    Run(10);
    assert(bodies[0].walk.Get() == State::Arrived && !bodies[0].steps);
    // プレイヤーが道の上に立っていれば、止まらずに回り込む。遠い道でも同じ。
    for (const int goal : {8, 25}) {
        Reset(Field(30, 11), {{2, 5}});
        players = {{5, 5}, {6, 5}, {5, 6}, {6, 6}};
        bodies[0].walk.Begin({goal, 5});
        const int frames = Run(500);
        assert(bodies[0].walk.Get() == State::Arrived && bodies[0].here == (Cell{goal, 5}) && frames < StepFrames * (goal + 6) + 20 && bodies[0].paths <= 1);
    }
    // 広い所で向かい合ったら、押し合わずにすれ違う。
    Reset(Field(30, 11), {{4, 5}, {15, 5}});
    bodies[0].walk.Begin({15, 5}); bodies[1].walk.Begin({4, 5});
    assert(Run(1000) < 200 && bodies[0].here == (Cell{15, 5}) && bodies[1].here == (Cell{4, 5}));
    // 1 マスの幅の道でも、片方が脇へどいて、両方が着く。
    Reset({"##############", "#............#", "######.#######", "##############"}, {{1, 1}, {12, 1}});
    bodies[0].walk.Begin({12, 1}); bodies[1].walk.Begin({1, 1});
    assert(Run(3000) < 1500 && bodies[0].here == (Cell{12, 1}) && bodies[1].here == (Cell{1, 1}));
    // 5 人が入り乱れても、全員着く。
    Reset(Field(20, 12), {{2, 2}, {12, 2}, {2, 9}, {12, 9}, {7, 5}});
    const Cell goals[] = {{12, 9}, {2, 9}, {12, 2}, {2, 2}, {7, 9}};
    for (int i = 0; i < 5; ++i) bodies[i].walk.Begin(goals[i]);
    assert(Run(3000) < 600);
    for (int i = 0; i < 5; ++i) assert(bodies[i].walk.Get() == State::Arrived && bodies[i].here == goals[i]);
    // 行き先がふさがったままなら、いつかは諦める。
    Reset(Field(20, 11), {{2, 5}});
    players = {{8, 5}};
    bodies[0].walk.Begin({8, 5});
    assert(Run(6000) < 3000 && bodies[0].walk.Get() == State::Stuck && !bodies[0].moving);
    // 途中でやめる。
    bodies[0].walk.Begin({2, 5}); bodies[0].walk.Cancel();
    assert(bodies[0].walk.Get() == State::Idle && !bodies[0].walk.Wants({2, 5}));
    std::puts("villager walk: ok");
}
