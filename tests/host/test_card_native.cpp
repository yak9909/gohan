#include "game/card_native.hpp"
#include "game/card_owner.hpp"
namespace check = gohan::game::card::owner_check;
static_assert(check::Matches(0xA9D510,7,0,42112));
static_assert(check::Matches(0xA7E790,4,0,42112));
static_assert(!check::Matches(0xA7E790,7,0,42112));
static_assert(!check::Matches(0xA7E790,8,0,42112));
#include <cassert>
using namespace gohan::game::card;

int main() {
    static_assert(TextField("T_vill_00") == Field::Town);
    static_assert(TextField("T_plyr_00") == Field::Player);
    static_assert(TextField("T_brth_00") == Field::Birthday);
    static_assert(TextField("T_dream_00") == Field::Dream);
    static_assert(TextField("S_dream_00") == Field::Dream);
    static_assert(TextField("T_nmb_00") == Field::Dream);
    static_assert(TextField("S_nmb_00") == Field::Dream);
    static_assert(TextField("T_rgstrtion_00") == Field::RegistrationDate);
    static_assert(TextField("T_cntry_00") == Field::Country);
    static_assert(Route(Field::Town).mode == 1 && Route(Field::Player).mode == 0);
    static_assert(Route(Field::Birthday).mode == 49 && Route(Field::Dream).mode == 10);
    static_assert(Route(Field::Dream).kind == InputKind::Name);
    static_assert(Route(Field::RegistrationDate).kind == InputKind::Date && Route(Field::RegistrationDate).mode == 46);
    const Identity own{1, 2, 2, true, true, true};
    Identity other = own; other.displayedPlayer = 3;
    Identity unstable = own; unstable.stable = false;
    Identity friendCard = own; friendCard.ownScreen = false;
    Identity moving = own; moving.neutral = false;
    const RouteContract full{true,true,true,true};
    unsigned mask = 0;
    // 同じ夢番地の縁取り・本文が重なっていても同じ項目だが、異なる文字の重なりは拒否。
    const HitTest hit{[](void *p, const char *pane) {
        const std::string_view name(pane);
        unsigned index = name == "S_dream_00" ? 6 : static_cast<unsigned>(TextField(name)) - 1;
        return (*static_cast<unsigned *>(p) & (1u << index)) != 0;
    }, &mask};
    for (unsigned i = 0; i < 6; ++i) {
        mask = 1u << i;
        assert(HitText(own, hit) == static_cast<Field>(i + 1));
        assert(HitText(other, hit) == Field::None);
        assert(HitText(moving, hit) == Field::None);
    }
    mask = (1u << 3) | (1u << 6);
    assert(HitText(own, hit) == Field::Dream);
    mask = 3;
    assert(HitText(own, hit) == Field::None);
    Session session;
    for (Field field : {Field::Town, Field::Player, Field::Birthday, Field::Dream, Field::Country, Field::RegistrationDate}) {
        assert(!session.Decide(field, own, {}));
        assert(!session.Decide(field, own, {true,true,false,true}));
        assert(!session.Decide(field, own, {true,true,true,false}));
        assert(!session.Decide(field, other, full));
        assert(!session.Decide(field, unstable, full));
        assert(!session.Decide(field, friendCard, full));
        assert(!session.Decide(field, moving, full));
        assert(session.Decide(field, own, full));
        assert(!session.Decide(field, own, full));
        assert(!session.Opened(0, own));
        assert(!session.Opened(4, other));
        assert(session.Opened(4, own));
        assert(!session.CanCommit(4, own, 0));
        assert(!session.CanCommit(4, own, 2));
        assert(!session.CanCommit(5, own, 1));
        assert(!session.CanCommit(4, other, 1));
        assert(!session.CanCommit(4, unstable, 1));
        assert(session.CanCommit(4, own, 1));
        const Identity childOnly{0, 0, 2, false, false, true};
        assert(session.TakeCommit(4, childOnly, 1));
        assert(!session.TakeCommit(4, childOnly, 1));
        assert(!session.Closed(5));
        assert(session.Closed(4));
        assert(!session.CanCommit(4, own, 1));
        assert(!session.Returned(moving));
        assert(!session.Returned(other));
        assert(!session.Returned(childOnly));
        assert(session.Returned(own));
        assert(session.State() == Phase::Idle);
    }
}
