// 地形エディターの、けっていする前の見せ方と戻し方。
#include "features/terrain/preview_rules.hpp"
#include <cassert>
#include <cstdio>
#include <string>
using namespace gohan::features::terrain;
using Event = Preview::Event;
using land::ReloadWhy;

namespace {
struct Town {
    land::Map map{};
    bool free = true, refuse = false, fits = true;
    int blocked = -1, waiting = -1; // 部屋を読み直さないと替えられない区画、用意を待つ区画
    std::string log;
    bool Free() const { return free; }
    bool Read(land::Map &out) const { out = map; return true; }
    ReloadWhy Why(const land::Map &now, const land::Map &next) const {
        if (blocked >= 0 && now[blocked] != next[blocked]) return ReloadWhy::Building;
        if (waiting >= 0 && now[waiting] != next[waiting]) return ReloadWhy::Cells;
        return ReloadWhy::None;
    }
    bool Fits(const land::Map &) const { return fits; }
    void Live(const land::Map &next) { log += 'L'; map = next; }
    void Reload(const land::Map &next) { log += 'R'; if (!refuse) map = next; }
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
    want[3] = 5; p.Want(want); p.Step(town); assert(town.log == "L" && town.map == want);
    p.Step(town); p.Want(want); p.Step(town); assert(town.log == "L");
    town.free = false; want[4] = 6; p.Want(want); p.Step(town); want[5] = 7; p.Want(want); p.Step(town); assert(town.log == "L");
    town.free = true; p.Step(town); assert(town.log == "LL" && town.map == want);
    // けっていせずに閉じると、開いた時の地形へ。断られても、戻るまで続ける。
    town.refuse = true; p.Cancel(); p.Want(want); p.Step(town); p.Step(town); assert(town.log == "LLRR" && p.Busy());
    town.free = false; p.Step(town); assert(town.log == "LLRR"); town.free = true; town.refuse = false;
    p.Step(town); assert(town.map == first && p.Busy() && p.Step(town) == Event::Restored && !p.Busy());
    // 部屋の読み直しが要る区画だけを後に残し、1 回だけ知らせる。
    town.log.clear(); town.blocked = 8; want = first; want[8] = 9; want[9] = 9;
    p.Begin(first); p.Want(want); assert(p.Step(town) == Event::Later && town.log == "L" && town.map[9] == 9 && town.map[8] == 1);
    p.Step(town); want[10] = 9; p.Want(want); assert(p.Step(town) == Event::None && town.map[10] == 9 && town.log == "LL");
    // けってい: 手が空いてから 1 回。その後は何もしない。
    town.free = false; p.Keep(); assert(p.Step(town) == Event::None); town.free = true;
    assert(p.Step(town) == Event::Commit && !p.Busy() && p.Target() == want && p.First() == first && p.Step(town) == Event::None);
    p.Cancel(); assert(!p.Busy());
    // 用意ができていない区画は、できるまで待つ。入り切らない間は替えない。
    town = {}; town.map = first; town.waiting = 2; want = first; want[2] = 3;
    p.Begin(first); p.Want(want); p.Step(town); p.Step(town); assert(town.log.empty()); town.waiting = -1; p.Step(town); assert(town.map == want);
    town.fits = false; want[3] = 3; p.Want(want); p.Step(town); assert(town.map[3] == 1);
    town.fits = true; want[2] = 1; p.Want(want); p.Step(town); assert(town.map == want);
    // 途中で止まったら、もう一度。
    town.map = first; p.Step(town); assert(town.map == first); p.Again(); p.Step(town); assert(town.map == want);
    std::puts("terrain preview: ok");
}
