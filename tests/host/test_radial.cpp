// ラジアルメニューの選び方と、出し方・閉じ方。
#include "features/radial/rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::features::radial;
constexpr std::uint16_t A = 1, B = 2, LR = 12;
static Event Go(Session &s, float x, float y, std::uint16_t buttons) { return s.Step({x, y, buttons}, 4, A, B); }
int main() {
    // 上・右・下・左の順。倒しが浅ければ選ばない
    assert(Pick(0, 1, 4, -1) == 0 && Pick(1, 0, 4, -1) == 1 && Pick(0, -1, 4, -1) == 2 && Pick(-1, 0, 4, -1) == 3 && Pick(.3f, .3f, 4, 0) == -1 && Pick(1, 0, 0, -1) == -1);
    // 境目（45 度）を少し越えても、選んでいる物のまま。大きく越えたら替わる
    assert(Pick(.74f, .67f, 4, 0) == 0 && Pick(.74f, .67f, 4, -1) == 1 && Pick(.87f, .5f, 4, 0) == 1);
    assert(Trigger(LR | B, A | B) == LR && Trigger(B, A | B) == B);
    Session s;
    // 押したまま倒して離すと決まる。離すのと同時に指が戻っていてもよい
    s.Begin(LR, LR);
    assert(Go(s, 0, 0, LR) == Event::None && Go(s, 1, 0, LR) == Event::Moved && s.Selected() == 1 && Go(s, 1, 0, LR) == Event::None);
    assert(Go(s, 0, 0, 4) == Event::Decided && s.Selected() == 1);
    // 倒さずに長く押して離すと閉じる。倒してから戻して離しても閉じる
    s.Begin(LR, LR);
    for (unsigned i = 0; i <= TapFrames; ++i) assert(Go(s, 0, 0, LR) == Event::None);
    assert(Go(s, 0, 0, 0) == Event::Closed);
    s.Begin(LR, LR);
    Go(s, 0, 0, LR); Go(s, 0, 1, LR);
    for (unsigned i = 0; i <= TapFrames; ++i) Go(s, 0, 0, LR);
    assert(s.Selected() == -1 && Go(s, 0, 0, 0) == Event::Closed);
    // 短く押すと出たまま。指を戻しても選んだままで、A で決まる。選んでいなければ A は効かない
    s.Begin(LR, LR);
    assert(Go(s, 0, 0, 0) == Event::None && !s.Holding() && Go(s, 0, 0, A) == Event::None);
    assert(Go(s, 0, -1, 0) == Event::Moved && Go(s, 0, 0, 0) == Event::None && s.Selected() == 2 && Go(s, 0, 0, A) == Event::Decided);
    s.Begin(0, 0);
    assert(Go(s, 0, 0, B) == Event::Closed);
    // 歩きながら出した時は、一度戻すまで選ばない。押していた B では閉じない
    s.Begin(LR, LR | B);
    assert(Go(s, 1, 0, LR | B) == Event::None && Go(s, 1, 0, LR) == Event::None && s.Selected() == -1);
    Go(s, 0, 0, LR);
    assert(Go(s, 1, 0, LR) == Event::Moved);
    // メニューを操作した後は、押していた A で決まらない
    s.Begin(0, A); s.Pause(A);
    Go(s, 0, 0, A); Go(s, 0, 1, A);
    assert(s.Selected() == 0 && Go(s, 0, 1, A) == Event::None && Go(s, 0, 1, 0) == Event::None && Go(s, 0, 1, A) == Event::Decided);
    std::puts("radial OK");
}
