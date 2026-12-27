// 持ち物の枠に印を付けて選ぶ時の判断。
#include "game/pocket_select_rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::pocket_select;

int main() {
    static_assert(SelectedWord(0xA001, 0x8000) == 0x80002001u);
    static_assert(SelectedWord(0x2001, 0xFFFF) == 0xFFFF2001u);
    static_assert(SelectedWord(0xFFFE, 0x8000) == 0);
    Marks m;
    assert(!m.Press(3, false) && m.Mask() == 0); // 選んでいない間は何もしない
    // 1 つ: 印が移る。同じ枠を押しても消えない
    m.Begin(Mode::One);
    assert(m.Mask() == 0 && m.First() == -1);
    assert(m.Press(5, false) && m.First() == 5 && m.Press(9, false) && m.First() == 9 && m.Count() == 1);
    assert(!m.Press(9, false) && !m.Press(2, true) && !m.Press(16, false) && !m.Press(19, false) && !m.Press(-1, false) && m.First() == 9 && m.Has(9) && !m.Has(16));
    m.Begin(Mode::Off);
    assert(m.Mask() == 0 && !m.Press(1, false));
    std::puts("pocket_select OK");
}
