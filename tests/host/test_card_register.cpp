#include "game/card_register.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::card::registration;
int main() {
    Name input{u'そ', u'ら', 0, u'残'}, accepted{};
    const Name old{u'旧', 0};
    accepted = old;
    assert(!AcceptedName(0, input, 6, accepted) && accepted == old);
    assert(!AcceptedName(1, input, 6, accepted) && accepted == old);
    assert(AcceptedName(2, input, 6, accepted) && accepted[0] == input[0] && accepted[1] == input[1]);
    assert(accepted[2] == 0 && accepted[3] == 0);
    assert(!AcceptedName(2, Name{}, 6, accepted));
    assert(!AcceptedName(2, {1, 2, 3, 4, 5, 6, 7, 8, 9}, 8, accepted));
    assert(!AcceptedName(2, {1, 2, 3, 4, 5, 6, 7, 0, 0}, 6, accepted));
    // 初期値の終端、未設定、幅上限、変更後の再編集で最新文字列を採用する。
    assert(InitialName(input, 6) == (Name{input[0], input[1]}));
    assert(InitialName(Name{}, 6) == Name{});
    assert(InitialName({1,2,3,4,5,6,7,8,9}, 6) == (Name{1,2,3,4,5,6}));
    assert(InitialName({1,2,3,4,5,6,7,8,9}, 17) == (Name{1,2,3,4,5,6,7,8}));
    assert(InitialName(old, 0) == Name{});
    assert(InitialName(accepted, 6) == accepted);
    const NamedId resident{0x9821, old, 0, 0x81};
    NamedId a = resident;
    assert(UpdateName(a, resident, accepted) && a.name == accepted && a.id == resident.id &&
           a.locale == resident.locale && a.attribute == resident.attribute);
    assert(!UpdateName(a, resident, old) && a.name == accepted);
    NamedId t{0x8001,old,0,0x42}, tr{0x8001,old,0,0x83};
    const auto ot=t, otr=tr;
    assert(UpdateTown(t,tr,ot,otr,accepted) && t.name==accepted && tr.name==accepted);
    assert(t.id==ot.id && tr.id==otr.id && t.locale==ot.locale && tr.attribute==otr.attribute);
    tr.id=0x8002;
    const auto snapshot=t;
    assert(!UpdateTown(t,tr,t,tr,old) && t==snapshot);
    assert(ValidBirthday(2,29) && ValidBirthday(12,31) && ValidBirthday(1,1));
    assert(!ValidBirthday(0,1) && !ValidBirthday(13,1) && !ValidBirthday(2,30) && !ValidBirthday(4,31));
    static_assert(InitialBirthday({2,29}, {1,1}) == Birthday{2,29});
    static_assert(InitialBirthday({0,0}, {7,12}) == Birthday{7,12});
    static_assert(InitialBirthday({13,31}, {0,0}) == Birthday{1,1});
    static_assert(InitialBirthday({12,31}, {7,12}) == Birthday{12,31});
    assert(!AcceptBirthday(0,2,29) && !AcceptBirthday(2,2,29) && AcceptBirthday(1,2,29));
    // 終了時は同じアドレスでも別世代/消滅済みの画面を操作しない。
    constexpr ActorToken own{0x1234, 0x812};
    static_assert(SameActor(own, own));
    static_assert(!SameActor(own, {own.address, own.process + 0x400}));
    static_assert(!SameActor(own, {0x5678, own.process}));
    static_assert(!SameActor(own, {}) && !SameActor({}, {}));
    static_assert(ProcessSlot(0x18) == 0x18 && ProcessSlot(0x418) == 0x218 && ProcessSlot(0x60D) == 0x20D);
    assert(BirthdayRequest(true, true, true, 2, 49, 0, 79));
    assert(!BirthdayRequest(false, true, true, 2, 49, 0, 79));
    assert(!BirthdayRequest(true, false, true, 2, 49, 0, 79));
    assert(!BirthdayRequest(true, true, false, 2, 49, 0, 79));
    assert(!BirthdayRequest(true, true, true, 1, 49, 0, 79));
    assert(!BirthdayRequest(true, true, true, 3, 49, 0, 79));
    assert(!BirthdayRequest(true, true, true, 2, 54, 0, 79));
    assert(!BirthdayRequest(true, true, true, 2, 49, 1, 79));
    assert(!BirthdayRequest(true, true, true, 2, 49, 0, 80));
    using gohan::game::card::Field;
    static_assert(ShutdownMode(Field::Town, 1) == 2 && ShutdownMode(Field::Player, 0) == 2);
    static_assert(ShutdownMode(Field::Birthday, 49) == 50);
    static_assert(ShutdownMode(Field::Town, 0) == 0 && ShutdownMode(Field::Birthday, 48) == 48);
    static_assert(ShutdownMode(Field::Dream, 49) == 49 && ShutdownMode(Field::None, 1) == 1);
    std::puts("card register: ok");
}