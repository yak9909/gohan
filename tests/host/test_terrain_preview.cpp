// 地形エディターの、けっていする前の見せ方と戻し方。
#include "features/terrain/preview_rules.hpp"
#include <cassert>
#include <cstdio>
#include <string>
using namespace gohan::features::terrain;
using Event = Preview::Event;
using land::Blocked;

namespace {
struct Town {
    land::Map map{};
    bool free = true, refuse = false, fits = true;
    Blocked why = Blocked::None;
    std::string log;
    bool Free() const { return free; }
    bool Read(land::Map &out) const { out = map; return true; }
    Blocked Why() const { return why; }
    bool Fits(const land::Map &) const { return fits; }
    bool Apply(const land::Map &next) { log += 'A'; if (!refuse) map = next; return !refuse; }
};
} // namespace

int main() {
    Town town;
    town.map.fill(1);
    const auto first = town.map;
    auto want = first;
    Preview p;
    assert(!p.Busy() && p.Step(town) == Event::None);
    // 選ぶたびに替わる。替えている途中に選んだ分は、終わってからまとめて。
    p.Begin(first);
    assert(p.Busy() && p.Step(town) == Event::None && town.log.empty());
    want[3] = 5; p.Want(want); p.Step(town); assert(town.log == "A" && town.map == want);
    p.Step(town); p.Want(want); p.Step(town); assert(town.log == "A");
    town.free = false; want[4] = 6; p.Want(want); p.Step(town); want[5] = 7; p.Want(want); p.Step(town); assert(town.log == "A");
    town.free = true; p.Step(town); assert(town.log == "AA" && town.map == want);
    // けっていせずに閉じると、開いた時の地形へ。断られても、戻るまで続ける。
    town.refuse = true; p.Cancel(); p.Want(want); p.Step(town); p.Step(town); assert(town.log == "AAAA" && p.Busy());
    town.free = false; p.Step(town); assert(town.log == "AAAA"); town.free = true; town.refuse = false;
    p.Step(town); assert(town.map == first && p.Busy() && p.Step(town) == Event::Restored && !p.Busy());
    // けってい: 手が空いてから 1 回。その後は何もしない。
    p.Begin(first); p.Want(want); p.Step(town);
    town.free = false; p.Keep(); assert(p.Step(town) == Event::None); town.free = true;
    assert(p.Step(town) == Event::Commit && !p.Busy() && p.Target() == want && p.First() == first && p.Step(town) == Event::None);
    p.Cancel(); assert(!p.Busy());
    // 用意ができるのを待つ。入り切らない間は替えない。
    town = {}; town.map = first; town.why = Blocked::Cells;
    p.Begin(first); p.Want(want); p.Step(town); town.why = Blocked::Shadows; p.Step(town); assert(town.log.empty());
    town.why = Blocked::None; p.Step(town); assert(town.map == want);
    town.fits = false; want[3] = 3; p.Want(want); p.Step(town); assert(town.map[3] == 5);
    town.fits = true; want[2] = 1; want[6] = 2; p.Want(want); p.Step(town); assert(town.map == want);
    // 途中で止まったら、もう一度。断られた時も。
    town.map = first; p.Step(town); assert(town.map == first); p.Again(); p.Step(town); assert(town.map == want);
    want[7] = 3; town.refuse = true; p.Want(want); p.Step(town); town.refuse = false; p.Step(town); assert(town.map == want);
    // この村では替えられない: 1 回だけ知らせる。
    town.why = Blocked::Heaps; want[8] = 3; p.Want(want); assert(p.Step(town) == Event::Blocked && p.Step(town) == Event::None);
    want[9] = 3; p.Want(want); assert(p.Step(town) == Event::None);
    std::puts("terrain preview: ok");
}
