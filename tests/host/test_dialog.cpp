// 確認の窓の触れ方: 乗ったまま離した時だけ決まる・開く前の指は使わない・A と B・答えは窓が消えてから 1 回だけ。
#include "ui/dialog_input.hpp"
#include <cassert>
#include <cstdio>

using Button = gohan::game::lyt::Dialog::Button;
namespace button = gohan::ui::input::button;
struct Fake {
    bool waiting = false;
    Button pressed = Button::None, decided = Button::None, answer = Button::None;
    bool Waiting() const { return waiting; }
    void SetPressed(Button b) { pressed = b; }
    void Decide(Button b) { decided = b; waiting = false; }
    Button TakeAnswer() { const auto a = answer; answer = Button::None; return a; }
};
static gohan::ui::input::Snapshot Touch(int x, int y) { gohan::ui::input::Snapshot s{}; s.touching = true; s.x = x; s.y = y; return s; }
int main() {
    using D = gohan::game::lyt::Dialog;
    assert(D::HitTest(D::NoX, D::ButtonY) == Button::No && D::HitTest(D::YesX, D::ButtonY) == Button::Yes && D::HitTest(160, D::ButtonY) == Button::None);
    assert(D::HitTest(D::NoX, 100) == Button::None && D::HitTest(0, D::ButtonY) == Button::None && D::HitTest(319, D::ButtonY) == Button::None);
    const gohan::ui::input::Snapshot none{};
    const auto yes = Touch(D::YesX, D::ButtonY), no = Touch(D::NoX, D::ButtonY), out = Touch(160, 60);
    Fake d;
    gohan::ui::DialogInput in;
    // 出てくる間からの指は、離すまで効かない
    in.Step(d, yes, 0); d.waiting = true;
    in.Step(d, yes, 0); assert(d.pressed == Button::None);
    in.Step(d, none, 0); assert(d.decided == Button::None);
    // 外へ出して離すと決まらない。隣のボタンへ滑らせても決まらない
    in.Step(d, yes, 0); assert(d.pressed == Button::Yes);
    in.Step(d, no, 0); assert(d.pressed == Button::None);
    in.Step(d, out, 0); in.Step(d, none, 0); assert(d.decided == Button::None);
    // 乗ったまま離すと決まり、窓が消えてから 1 回だけ答えが来る
    in.Step(d, yes, 0); assert(in.Step(d, none, 0) == Button::None && d.decided == Button::Yes);
    assert(in.Step(d, none, 0) == Button::None);
    d.answer = Button::Yes;
    assert(in.Step(d, none, 0) == Button::Yes && in.Step(d, none, 0) == Button::None);
    d = {}; d.waiting = true;
    in.Step(d, none, button::B); assert(d.decided == Button::No);
    d = {}; d.waiting = true;
    in.Step(d, none, button::A); assert(d.decided == Button::Yes);
    std::puts("dialog OK");
}
