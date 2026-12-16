// 模様替えのゴミ箱: 当たりの範囲・記録の番号・掴んでいる家具の控え・ON の頼み直しの数え方。
#include "core/ask_gate.hpp"
#include "game/room_trash_rules.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::room_trash::rules;

int main() {
    // 当たりは左下の隅。画面の端の外も含む。
    assert(Over(0, 239) && Over(0, 194) && Over(41, 239));
    assert(!Over(42, 239) && !Over(0, 193) && !Over(160, 120));

    constexpr std::uint32_t table = 0x00B48000;
    assert(RecordIndex(table, table) == 0);
    assert(RecordIndex(table, table + RecordBytes * 111) == 111);
    assert(RecordIndex(table, table + RecordBytes * 112) == -1);
    assert(RecordIndex(table, table + 4) == -1);
    assert(RecordIndex(table, table - RecordBytes) == -1 && RecordIndex(table, 0) == -1);

    HeldList held;
    assert(held.Add(5) && held.Add(0) && held.Add(111));
    assert(!held.Add(5) && !held.Add(-1) && !held.Add(112));
    assert(held.Items().size() == 3 && held.Find(0) && !held.Find(1));
    held.Find(111)->chip = 0x1234;
    held.Filter([](const Held &entry) { return entry.record != 5; });
    assert(held.Items().size() == 2 && held.Items()[0].record == 0 && held.Items()[1].record == 111);
    assert(held.Items()[1].chip == 0x1234 && !held.Find(5));
    held.Clear();
    // 全部を掴んでも溢れない。足し直した物に前の控えは残らない。
    for (int i = 0; i < RecordCount; ++i) assert(held.Add(i));
    assert(held.Items().size() == std::size_t(RecordCount) && !held.Find(1)->chip);

    // 毎フレームの頼み直しは 1 回の操作。間が空くと新しい操作。
    gohan::core::AskGate gate;
    assert(!gate.Step(false) && gate.Step(true));
    for (int i = 0; i < 100; ++i) assert(!gate.Step(true));
    for (unsigned i = 1; i < gohan::core::AskGate::Gap; ++i) assert(!gate.Step(false));
    assert(!gate.Step(true)); // まだ間が足りない
    for (unsigned i = 0; i < gohan::core::AskGate::Gap; ++i) assert(!gate.Step(false));
    assert(gate.Step(true));
    std::puts("room trash: ok");
    return 0;
}
