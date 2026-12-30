// 住民に品を置かせる手順（game/villager_drop）と、仕事の計算（game/villager_plan）。
#include "game/villager_drop.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>
#include <utility>

using namespace gohan::game::villager;
using State = Drop::State;
namespace {
enum class Act { None, Walk, Face, Put };
struct World {
    Cell here{5, 5}, to{}, stepping{};
    std::set<std::pair<int, int>> full;  // 品のあるマス
    std::set<std::pair<int, int>> walls; // 立てないマス
    Act act = Act::None;
    int left = 0, busy_asks = 0, refusals = 0, asks = 0, answers = 0, delay = 0;
    bool markers = true, road = true, steal = false;
    Cell placed{-1, -1};
} w;
bool Has(const std::set<std::pair<int, int>> &set, Cell cell) { return set.count({cell.x, cell.y}) != 0; }
void Start(Act act) { w.act = act; w.left = 3; }
const WalkPort walk{
    [] { return w.act != Act::None; },
    [] { w.act = Act::None; w.left = 0; },
    [] { return w.left == 0; },
    [] {},
    [] { return false; },
    [](Cell to) { w.to = to; return w.road; },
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
bool throwing = false;
const NurturePort nurture{}; // 育てる流れは test_villager_nurture で見る
const DropPort port{
    walk,
    [](Cell cell) { return !Has(w.full, cell); },
    [](Cell stand, Cell) { return !Has(w.walls, stand); },
    [](Cell cell) {
        assert(throwing || Distance(cell, w.here) == 1); // となりに立っている
        if (w.steal) { w.full.insert({cell.x, cell.y}); w.steal = false; }
        Start(Act::Face);
    },
    [] { return w.act == Act::Face && !w.left; },
    [] { Start(Act::Put); },
    [] { return w.act == Act::Put && !w.left; },
    [] { return w.markers && w.act == Act::Put && w.left == 1; },
    [](Cell cell) {
        if (w.busy_asks) { --w.busy_asks; return Answer::Waiting; }
        ++w.asks;
        w.placed = cell;
        w.answers = w.delay;
        return Answer::Accepted;
    },
    [] {
        if (w.answers) { --w.answers; return Answer::Waiting; }
        if (w.refusals) { --w.refusals; w.full.insert({w.placed.x, w.placed.y}); return Answer::Refused; }
        w.full.insert({w.placed.x, w.placed.y});
        return Answer::Accepted;
    },
    nurture,
    [] { return false; },
    [] { return false; },
    [](Cell stand) { return !Has(w.walls, stand); },
};
State Run(Drop &drop, int frames) {
    for (int i = 0; i < frames && drop.Busy(); ++i) {
        drop.Step(port);
        if (w.left && --w.left == 0 && w.act == Act::Walk) w.here = w.stepping;
    }
    return drop.Get();
}
void Plan() {
    // 近い順に、重ならず、抜けず。
    std::set<std::pair<int, int>> seen;
    int ring = 0;
    for (int i = 0; i < CellsWithin(4); ++i) {
        const Cell cell = Nearby({10, 20}, i);
        const int dx = cell.x < 10 ? 10 - cell.x : cell.x - 10, dy = cell.y < 20 ? 20 - cell.y : cell.y - 20;
        const int far = dx > dy ? dx : dy;
        assert(far >= ring && far <= 4 && seen.insert({cell.x, cell.y}).second);
        ring = far;
    }
    assert(seen.size() == 81 && Nearby({10, 20}, 0) == (Cell{10, 20}));
    // 3 回の木は 3 打目、5 回の木は 4 打目で倒れる。
    assert(!FellsNext(3, 1) && FellsNext(3, 2) && !FellsNext(5, 2) && FellsNext(5, 3) && FellsNext(1, 0));
    HitCell at;
    assert(FindHits({16, 16}, at) && at.word == 0 && at.shift == 0);
    assert(FindHits({17, 17}, at) && at.word == 5 && at.shift == 2);
    assert(!FindHits({15, 20}, at) && !FindHits({96, 20}, at) && !FindHits({20, 0}, at) && !FindHits({20, 90}, at));
    // 知らせのバイトの並び。
    std::uint8_t bytes[22];
    const auto erase = MakeErase({0x002B, 0}, 7, {40, 50});
    std::memcpy(bytes, &erase, 8);
    assert(bytes[0] == 0x2B && !bytes[2] && bytes[4] == 7 && bytes[5] == 40 && bytes[6] == 50);
    const auto place = MakePlace({0x0014, 0}, 2, 7, {40, 50});
    std::memcpy(bytes, &place, 22);
    assert(bytes[0] == 0xFE && bytes[1] == 0x7F && bytes[4] == 0x14 && bytes[8] == 0xFE);
    assert(bytes[12] == (0x0D << 2 | 2) && bytes[13] == 0x0C && !bytes[14] && bytes[18] == 7 && bytes[19] == 40 && bytes[20] == 50);
}
// 近さは、となりの立てるマスまでの上下左右の歩数で比べる。
void Near() {
    const auto open = [](Cell cell) { return !(cell == Cell{10, 11}) && cell.x < 40; };
    const auto rank = [&](Cell cell) { return Nearness(cell, {10, 10}, open); };
    assert(Steps({3, 4}, {5, 1}) == 5);
    assert(Approach({11, 10}, {10, 10}, open) == 0 && Approach({11, 11}, {10, 10}, open) == 1 && Approach({50, 10}, {10, 10}, open) == Unreachable);
    assert(rank({10, 9}) == rank({9, 10}));     // どちら向きでも同じ
    assert(rank({10, 9}) < rank({11, 11}) && rank({11, 11}) < rank({12, 11}) && rank({9, 9}) < rank({10, 13}));
    assert(rank({12, 12}) < rank({50, 10}));    // となりに立てない物は最後
}
} // namespace
int main() {
    static_assert(PackItem(UnpackItem(0x80002001u)) == 0x80002001u);
    static_assert(PackItem(UnpackItem(0xFFFF2001u)) == 0xFFFF2001u);
    static_assert(PackItem(UnpackItem(0x8000A001u)) == 0x8000A001u);
    static_assert(PackItem(UnpackItem(0x0000A001u)) == 0x0000A001u);
    Plan();
    Near();
    Drop drop;
    assert(drop.Step(port) == State::Idle);
    // 頼まれたマスのとなりへ行って置く。立つのは、今いる所に近い側。
    for (const bool markers : {true, false}) { // コマを見逃しても、頼むのは 1 回
        w = {}; w.markers = markers; w.delay = 5; drop.Begin({9, 5});
        assert(!drop.Claims({9, 5}));
        Run(drop, 2);
        assert(drop.Claims({9, 5}) && drop.Claims({8, 5}) && !drop.Claims({10, 5}));
        assert(Run(drop, 1000) == State::Placed && w.placed == (Cell{9, 5}) && w.here == (Cell{8, 5}) && w.asks == 1);
        assert(!drop.Claims({9, 5}));
    }
    // 空いていなければ近くへ。
    w = {}; w.full = {{9, 5}}; drop.Begin({9, 5});
    assert(Run(drop, 1000) == State::Placed && Distance(w.placed, {9, 5}) <= 2 && !(w.placed == Cell{9, 5}));
    // 向いた後にふさがった時、断られた時は、別のマスへ置き直す。
    w = {}; w.steal = true; drop.Begin({9, 5});
    assert(Run(drop, 1000) == State::Placed && !(w.placed == Cell{9, 5}) && w.asks == 1);
    w = {}; w.refusals = 1; drop.Begin({9, 5});
    assert(Run(drop, 1000) == State::Placed && !(w.placed == Cell{9, 5}) && w.asks == 2);
    // 頼む枠が空いていなければ、空くまで待つ。
    w = {}; w.busy_asks = 20; drop.Begin({9, 5});
    assert(Run(drop, 1000) == State::Placed && w.placed == (Cell{9, 5}));
    w = {}; w.busy_asks = 100000; drop.Begin({9, 5});
    assert(Run(drop, 2000) == State::Failed && !w.asks);
    // 道が無い、どこも空いていない時は諦める。
    w = {}; w.road = false; drop.Begin({9, 5});
    assert(Run(drop, 2000) == State::NoPlace && !w.asks);
    w = {}; for (int i = 0; i < CellsWithin(Drop::Rings); ++i) { const Cell c = Nearby({9, 5}, i); w.full.insert({c.x, c.y}); }
    drop.Begin({9, 5});
    assert(Run(drop, 10) == State::NoPlace);
    // 決めたマスだけ: となりに全部立てなければ、離れた所から投げ入れる。替えのマスには置かない。
    const auto surround = [] { for (const Cell c : {Cell{20, 19}, Cell{20, 21}, Cell{19, 20}, Cell{21, 20}}) w.walls.insert({c.x, c.y}); };
    w = {}; surround(); drop.Begin({20, 20}, true);
    throwing = true;
    assert(Run(drop, 3000) == State::Placed && w.placed == (Cell{20, 20}) && Steps(w.here, w.placed) >= 2);
    w = {}; w.full.insert({20, 20}); drop.Begin({20, 20}, true);
    assert(Run(drop, 3000) == State::NoPlace && !w.asks);
    std::puts("villager drop: ok");
}
