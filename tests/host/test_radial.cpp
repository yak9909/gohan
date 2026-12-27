// ラジアルメニューの選び方と、出し方・閉じ方。
#include "features/radial/rules.hpp"
#include "game/radial_pop.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::features::radial;
constexpr std::uint16_t A = 1, B = 2, LR = 12;
static Event Go(Session &s, float x, float y, std::uint16_t buttons) { return s.Step({x, y, buttons}, 4, A, B); }
static int At(float x, float y, int now = -1) { return Pick(Aim(x, y), 4, now); }
static void TestPop() {
    using gohan::game::radial_board::Pop;
    Pop p;
    p.Begin();
    int first[Pop::Slots]{}, full[Pop::Slots]{};
    for (int frame = 1; frame <= Pop::Delay * (Pop::Slots - 1) + Pop::Frames; ++frame) {
        p.Step(true);
        for (int i = 0; i < Pop::Slots; ++i) {
            if (!first[i] && p.Slot(i) > 0) first[i] = frame;
            if (!full[i] && p.Slot(i) == 1) full[i] = frame;
        }
    }
    for (int i = 0; i < Pop::Slots; ++i) assert(first[i] == 1 + Pop::Delay * i && full[i] == first[i] + Pop::Frames - 1); // 上から順に、同じ長さで
    assert(p.Whole() == 1 && !p.Gone());
    for (int i = 0; i < Pop::Frames; ++i) { assert(!p.Gone()); p.Step(false); }
    assert(p.Gone()); // 消える時は一緒に
    // 出切る前に閉じて、また出す
    p.Begin(); p.Step(true); p.Step(true); p.Step(false); p.Step(false);
    assert(p.Gone());
    for (int i = 0; i < 20; ++i) p.Step(true);
    for (int i = 0; i < Pop::Slots; ++i) assert(p.Slot(i) == 1);
}
int main() {
    TestPop();
    // 上・右・下・左の順。真ん中と、ボタンの間の斜めでは選ばない
    assert(At(0, 1) == 0 && At(1, 0) == 1 && At(0, -1) == 2 && At(-1, 0) == 3 && At(0, 0) == -1 && At(.1f, .2f) == -1 && At(.7f, .7f) == -1);
    // 半分ほど倒せば届く。合わせた物は少し広く取り、大きく外れると戻る
    assert(At(0, .5f) == 0 && At(.6f, .8f) == -1 && At(.6f, .8f, 0) == 0 && At(.7f, .7f, 0) == -1 && At(.9f, .4f, 0) == 1);
    // 倒し切った先は、向きによらず同じ遠さ（1 を超える値が来ても）
    const auto far = Aim(1.2f, 0), slant = Aim(1, 1);
    assert(std::fabs(far.x - Reach) < 1e-4f && std::fabs(std::sqrt(slant.x * slant.x + slant.y * slant.y) - Reach) < 1e-4f);
    // どの向きでも、2 つのボタンの両方に入る所は無い（Touch の丸が重ならない）
    assert(2 * Touch < std::sqrt(2.0f));
    assert(Trigger(LR | B, A | B) == LR && Trigger(B, A | B) == B);
    Session s;
    // 押したまま合わせて離すと決まる。離すのと同時に指が戻っていてもよい
    s.Begin(LR, LR);
    assert(Go(s, 0, 0, LR) == Event::None && Go(s, 1, 0, LR) == Event::Moved && s.Selected() == 1 && s.Cursor().x > 1 && Go(s, 1, 0, LR) == Event::None);
    assert(Go(s, 0, 0, 4) == Event::Decided && s.Selected() == 1);
    // 合わせずに長く押して離すと閉じる。合わせてから戻して離しても閉じる
    s.Begin(LR, LR);
    for (unsigned i = 0; i <= TapFrames; ++i) assert(Go(s, 0, 0, LR) == Event::None);
    assert(Go(s, 0, 0, 0) == Event::Closed);
    s.Begin(LR, LR);
    Go(s, 0, 0, LR); Go(s, 0, 1, LR);
    for (unsigned i = 0; i <= TapFrames; ++i) Go(s, 0, 0, LR);
    assert(s.Selected() == -1 && Go(s, 0, 0, 0) == Event::Closed);
    // 短く押すと出たまま。合わせている間の A で決まる。外れていれば A は効かない
    s.Begin(LR, LR);
    assert(Go(s, 0, 0, 0) == Event::None && !s.Holding() && Go(s, 0, 0, A) == Event::None);
    assert(Go(s, 0, -1, 0) == Event::Moved && Go(s, 0, 0, 0) == Event::None && s.Selected() == -1 && Go(s, 0, 0, A) == Event::None);
    assert(Go(s, 0, -1, 0) == Event::Moved && Go(s, 0, -1, A) == Event::Decided && s.Selected() == 2);
    s.Begin(0, 0);
    assert(Go(s, 0, 0, B) == Event::Closed);
    // 倒したまま出しても、すぐに動く。押していた B では閉じない
    s.Begin(LR, LR | B);
    assert(Go(s, 1, 0, LR | B) == Event::Moved && s.Selected() == 1 && s.Cursor().x > 1);
    // 倒していた向きのまま短く押して離しただけでは、開かない。出たままで、A で決まる
    assert(Go(s, 1, 0, 0) == Event::None && !s.Holding() && s.Selected() == 1 && Go(s, 1, 0, A) == Event::Decided);
    // 別のボタンへ動かすか、長く押していれば、離して決まる
    s.Begin(LR, LR);
    assert(Go(s, 1, 0, LR) == Event::Moved && Go(s, 0, 1, LR) == Event::Moved && Go(s, 0, 1, 0) == Event::Decided && s.Selected() == 0);
    s.Begin(LR, LR);
    for (unsigned i = 0; i <= TapFrames; ++i) Go(s, 1, 0, LR);
    assert(Go(s, 1, 0, 0) == Event::Decided);
    // メニューを操作した後は、押していた A で決まらない
    s.Begin(0, A); s.Pause(A);
    Go(s, 0, 0, A); Go(s, 0, 1, A);
    assert(s.Selected() == 0 && Go(s, 0, 1, A) == Event::None && Go(s, 0, 1, 0) == Event::None && Go(s, 0, 1, A) == Event::Decided);
    std::puts("radial OK");
}
