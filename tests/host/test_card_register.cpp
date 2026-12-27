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
    assert(!AcceptBirthday(0,2,29) && !AcceptBirthday(2,2,29) && AcceptBirthday(1,2,29));
    std::puts("card register: ok");
}