#include "game/card_country.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::card::country;
int main() {
    unsigned count = 0;
    for (unsigned i = 0; i < 256; ++i) if (ValidCountry(i)) ++count;
    assert(count == 118);
    Location old{1, 13}, current = old;
    assert(!Update(current, old, 49, false, true) && current == old);
    assert(!Update(current, old, 49, true, false) && current == old);
    assert(!Update(current, old, 53, true, true) && current == old);
    assert(Update(current, old, 1, true, true) && current == old);
    assert(Update(current, old, 49, true, true) && (current == Location{49, 0}));
    const Location next = current;
    assert(!Update(current, old, 77, true, true) && current == next);
    assert(Update(current, next, 77, true, true) && (current == Location{77, 0}));
    Location unset{};
    assert(Update(unset, {}, 1, true, true) && (unset == Location{1, 0}));
    std::puts("card country: ok");
}