// 持ち物の枠に印を付けて選ぶ時の判断。
#include "game/pocket_select_rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::pocket_select;

int main() {
    Marks m;
    assert(!m.Press(3, false) && m.Mask() == 0); // 選んでいない間は何もしない
    // 複数: 押すたびに付け外し
    m.Begin(Mode::Many);
    assert(m.Press(0, false) && m.Press(15, false) && m.Press(7, false) && m.Count() == 3 && m.Mask() == 0x8081);
    assert(m.Press(7, false) && !m.Has(7) && m.Count() == 2);
    assert(!m.Press(4, true) && !m.Press(16, false) && !m.Press(19, false) && !m.Press(-1, false) && m.Mask() == 0x8001); // 空・手紙・ゴミ箱
    assert(!m.Has(16) && m.First() == 0);
    // 1 つ: 印が移る。同じ枠を押しても消えない
    m.Begin(Mode::One);
    assert(m.Mask() == 0 && m.First() == -1);
    assert(m.Press(5, false) && m.First() == 5 && m.Press(9, false) && m.First() == 9 && m.Count() == 1);
    assert(!m.Press(9, false) && !m.Press(2, true) && m.First() == 9);
    m.Begin(Mode::Off);
    assert(m.Mask() == 0 && !m.Press(1, false));
    std::puts("pocket_select OK");
}
