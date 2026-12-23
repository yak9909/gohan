// 種や苗から育てて見せる手順と、起源の計算（game/villager_nurture）、置く手順（game/villager_drop）への組み込み。
#include "game/villager_drop.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

using namespace gohan::game::villager;
using State = Nurture::State;
namespace {
// 表の代役。段の並びと区分だけを、ゲームの表と同じ形で持つ。
Species Row(unsigned id) {
    Species row;
    const auto chain = [&](unsigned first, unsigned last, unsigned kind, unsigned fruit) {
        if (id < first || id > last) return;
        row.next = id < last ? std::uint16_t(id + 1) : 0;
        row.kind = std::uint8_t(id == first ? kind : kind + 1);
        row.fruit = std::uint16_t(fruit);
    };
    chain(0x22, 0x26, 3, 0x7FFE); chain(0x27, 0x2B, 7, 0x7FFE); chain(0x2C, 0x30, 5, 0x2006); chain(0x3A, 0x3E, 3, 0x2001);
    chain(0x53, 0x57, 3, 0x2007); chain(0x6C, 0x70, 3, 0x7FFE);
    if (id >= 0x36 && id <= 0x39) { chain(0x36, 0x39, 26, 0x7FFE); if (id > 0x36) row.kind = 25; }
    for (unsigned first = 0x80; first <= 0x95; first += 3) chain(first, first + 2, 22, 0x7FFE);
    if (id >= 0x71 && id <= 0x75) row.kind = 4;
    if (id >= 0x76 && id <= 0x7B) row.kind = 8;
    if (id >= 0x9F && id <= 0xC7) row.kind = 11;
    if (id >= 0xCE && id <= 0xF7) row.kind = 19;
    return row;
}
void Expect(unsigned id, unsigned first, unsigned origin, unsigned show, bool later, unsigned flags = 0) {
    const auto g = GrowthOf({std::uint16_t(id), std::uint16_t(flags)}, Row);
    assert(g.known && g.first.id == first && g.origin.id == origin && g.show.id == show && g.later == later);
}
void Unknown(unsigned id, unsigned flags = 0) { assert(!GrowthOf({std::uint16_t(id), std::uint16_t(flags)}, Row).known); }
void Origins() {
    Expect(0x26, 0x22, 0x202C, 0x3414, true); Expect(0x22, 0x22, 0x202C, 0x3414, false); Expect(0x23, 0x22, 0x202C, 0x3414, true);
    Expect(0x2B, 0x27, 0x202D, 0x3415, true); Expect(0x39, 0x36, 0x200D, 0x200D, true); Expect(0x30, 0x2C, 0x2006, 0x2006, true);
    Expect(0x82, 0x80, 0x202E, 0x3416, true); Expect(0x97, 0x95, 0x2035, 0x3416, true); Expect(0x91, 0x8F, 0x2033, 0x3416, true);
    Expect(0x9F, 0x9F, 0x2038, 0x3413, false); Expect(0xC7, 0xC7, 0x2060, 0x3413, false);
    Expect(0x73, 0x22, 0x202C, 0x3414, true); Expect(0x7B, 0x27, 0x202D, 0x3415, true); Expect(0x70, 0x6C, 0x20CD, 0x20CD, true);
    Expect(0x3E, 0x3A, 0x2001, 0x2001, true); Expect(0x3E, 0x3A, 0x200E, 0x200E, true, 8); // 特産の、できのいい実
    Expect(0x57, 0x53, 0x2007, 0x2007, true, 8);                                         // 特産にならない実には、できのいい物が無い
    assert(GrowthOf({0x3E, 8}, Row).first.flags == 8);
    for (const unsigned id : {0x00, 0x02, 0x0A, 0x7C, 0x98, 0x9E, 0xC8, 0xCA, 0xCE, 0xFB, 0x2001, 0x202C, 0x7FFE}) Unknown(id);
    Unknown(0x26, 0x8000);
}

struct World {
    std::string log;
    int left = 0, hole_delay = 0, waits = 0;
    char cell = '.'; // . = 空き、o = 穴、f = 最初の段階、g = 目的の物
    char asked = 0;
    NurturePort::Tool tool = NurturePort::Tool::None;
    bool markers = true, rock = false, refuse = false, robbed = false;
    int digs = 0, closes = 0, pours = 0;
    Cell here{5, 6}, to{};
} w;
void Act(const char *name) { w.log += name; w.log += ' '; w.left = 6; }
const WalkPort walk{ // 1 歩で着く
    [] { return false; }, [] {}, [] { return true; }, [] {}, [] { return false; }, [](Cell to) { w.to = to; return true; }, [] { return w.here; },
    [](Cell &to) { if (w.here == w.to) return false; to = w.to; return true; }, [](Cell to) { w.here = to; }, [](Cell) { return true; }, [](Cell) { return false; }, [](Cell) { return false; },
    [](Cell) { return 0.0f; }, [] { return 20u; },
};
using Tool = NurturePort::Tool;
const NurturePort port{
    [](Tool tool) { w.tool = tool; Act(tool == Tool::Scoop ? "scoop" : tool == Tool::Can ? "can" : "away"); },
    [] { return !w.left; },
    [](Cell) { Act("face"); }, [] { return !w.left; },
    [] { assert(w.tool == Tool::Scoop); Act("swing"); },
    [] { Act("dig"); },
    [](Cell) {}, [] { return w.markers && w.left == 3; },
    [](Cell) { ++w.digs; if (w.rock) return false; w.hole_delay = 10; return true; },
    [](Cell) { return w.cell == 'o'; },
    [] { Act("think"); },
    [](Cell) { assert(w.cell == 'o'); Act("toss"); },
    [] { Act("cover"); },
    [](Cell) {}, [] { return w.markers && w.left == 3; },
    [](Cell) { assert(w.cell == 'o'); ++w.closes; w.cell = '.'; },
    [](Cell) { assert(w.tool == Tool::Can && (w.cell == 'f' || w.robbed)); Act("pour"); },
    [] { ++w.pours; }, [] { w.log += "poured "; },
    [] { return !w.left; },
    [](Cell) { if (w.cell != 'f') return false; w.cell = '.'; w.log += "clear "; return true; },
    [](Cell, bool goal) {
        assert(w.cell == '.');
        if (w.waits) { --w.waits; return Answer::Waiting; }
        w.asked = goal ? 'g' : 'f';
        w.log += goal ? "goal " : "first ";
        return Answer::Accepted;
    },
    [] { if (w.refuse) return Answer::Refused; w.cell = w.asked; return Answer::Accepted; },
};
template <class Machine, class Step> void Run(Machine &machine, Step step) {
    for (int i = 0; i < 4000 && machine.Busy(); ++i) {
        step();
        if (w.left) --w.left;
        if (w.hole_delay && --w.hole_delay == 0) w.cell = 'o';
        if (w.robbed && w.cell == 'f') w.cell = 'x';
    }
    assert(!machine.Busy() && w.tool == Tool::None); // どう終わっても道具は戻す
}
State Grow(bool later) {
    Nurture nurture;
    nurture.Begin({5, 5}, later);
    Run(nurture, [&] { nurture.Step(port); });
    return nurture.Get();
}
void Steps() {
    for (const bool markers : {true, false}) { // コマを見逃しても、掘るのも閉じるのも 1 回だけ
        w = {}; w.markers = markers;
        assert(Grow(true) == State::Done && w.cell == 'g' && w.digs == 1 && w.closes == 1 && w.pours > 0);
        assert(w.log == "scoop face swing dig think toss swing cover first can pour poured clear goal away ");
        w = {}; w.markers = markers; // 埋めて出る物が目的の物なら、水はやらない
        assert(Grow(false) == State::Done && w.cell == 'f' && !w.pours);
        assert(w.log == "scoop face swing dig think toss swing cover first away ");
    }
    w = {}; w.waits = 5; assert(Grow(true) == State::Done && w.cell == 'g');   // 頼みの枠が空くまで待つ
    w = {}; w.rock = true; assert(Grow(true) == State::NoHole && w.cell == '.'); // 掘れなければ、何も変えない
    w = {}; w.refuse = true; assert(Grow(true) == State::Failed);
    w = {}; w.robbed = true; assert(Grow(true) == State::Failed && w.cell == 'x'); // 水をやる前に誰かが掘った物は、消さない
}
bool grows = true;
const DropPort drop_port{
    walk, [](Cell) { return true; }, [](Cell, Cell) { return true; }, [](Cell) { Act("plain"); }, [] { return !w.left; }, [] {},
    [] { return true; }, [] { return true; }, [](Cell) { return Answer::Accepted; }, [] { return Answer::Accepted; },
    port, [] { return grows; }, [] { return true; },
};
void InDrop() {
    for (const bool growing : {true, false}) {
        w = {}; grows = growing;
        Drop drop;
        drop.Begin({5, 5});
        Run(drop, [&] { drop.Step(drop_port); });
        assert(drop.Get() == Drop::State::Placed && (w.cell == 'g') == growing && (w.log == "plain ") == !growing);
    }
    w = {}; w.rock = true; grows = true; // どこも掘れない。試す回数の上限で終わる
    Drop drop;
    drop.Begin({5, 5});
    Run(drop, [&] { drop.Step(drop_port); });
    assert(drop.Get() == Drop::State::NoPlace && w.digs > 1);
}
} // namespace
int main() {
    Origins();
    Steps();
    InDrop();
    std::puts("villager nurture: ok");
}
