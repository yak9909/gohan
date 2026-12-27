#include "game/card_touch.hpp"
#include <cassert>
using namespace gohan::game::card;
using namespace gohan::game::card::touch;
int main() {
    constexpr unsigned all = Mask(Field::Town) | Mask(Field::Player) | Mask(Field::Birthday) | Mask(Field::Dream);
    Gesture gesture;
    for (const auto field : {Field::Town, Field::Player, Field::Birthday, Field::Dream}) {
        auto out = gesture.Step(field, true, false, all);
        assert(out.paint == field && out.focus && !out.sound && out.decided == Field::None);
        out = gesture.Step(field, true, true, all);
        assert(out.paint == field && !out.focus);
        assert(gesture.Step(Field::None, true, true, all).paint == Field::None);
        out = gesture.Step(field, true, true, all);
        assert(out.paint == field && out.focus);
        out = gesture.Step(field, false, true, all);
        assert(out.paint == field && out.sound && out.deciding && out.frame == 0 && out.decided == Field::None);
        for (unsigned i = 1; i < DecideFrames; ++i) {
            out = gesture.Step(Field::None, false, false, all);
            assert(out.paint == field && out.deciding && out.frame == i && out.decided == Field::None && !out.sound);
        }
        out = gesture.Step(Field::None, false, false, all);
        assert(out.decided == field && out.paint == Field::None);
        assert(gesture.Step(Field::None, false, false, all).decided == Field::None);
    }
    // 押し始めが欄外、別の欄に離上、押下中断、対応外の欄、持ったまま復帰は決定しない。
    gesture.Step(Field::None, true, false, all);
    assert(gesture.Step(Field::Town, true, true, all).paint == Field::None);
    assert(!gesture.Step(Field::Town, false, true, all).sound);
    gesture.Step(Field::Town, true, false, all);
    assert(!gesture.Step(Field::Player, false, true, all).sound);
    gesture.Step(Field::Town, true, false, all);
    gesture.Reset();
    assert(gesture.Step(Field::Town, true, true, all).paint == Field::None);
    assert(!gesture.Step(Field::Town, false, true, all).sound);
    assert(gesture.Step(Field::Town, true, false, Mask(Field::Player)).paint == Field::None);
    assert(!gesture.Step(Field::Town, false, true, all).sound);
    gesture.Step(Field::Town, true, false, all);
    assert(!gesture.Step(Field::Town, false, true, Mask(Field::Player)).sound);
    const auto touch = Feedback(false, 0);
    assert(touch.y == -1.0f && touch.top == 0x0088FFu && touch.bottom == 0x0033FFu);
    const auto first = Feedback(true, 1);
    assert(first.y == 0.0f && first.top == 0x19FFAFu && first.bottom == 0x78E600u);
    const auto last = Feedback(true, 10);
    assert(last.top == 0x23FF00u && last.bottom == 0x78500Au);
}
