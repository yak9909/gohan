#include "game/card_dream.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::card::dream;
int main() {
    static_assert(Initial(1234, true).digits == 12);
    static_assert(Initial(Maximum, true).value == Maximum);
    static_assert(!Initial(Maximum + 1, true).digits && !Initial(0, false).digits);
    const SavedAddress old{1234, 1, 0}, changed{1235, 1, 0};
    InputSession s;
    assert(s.Begin(42, old, Initial(1234, true)) && s.Busy());
    assert(!s.Begin(42, old, {}) && !s.Attach(0));
    assert(s.Attach(77) && !s.Attach(78) && !s.End(78, 1, 9999));
    assert(s.End(77, 1, 9999) && s.Valid() && s.Number() == 9999);
    assert(s.Commit(42, old) && !s.Commit(41, old) && !s.Commit(42, changed));
    assert(!s.End(77, 1, 3));
    s.Clear();
    assert(s.Begin(42, old, {}) && s.Attach(77) && s.End(77, 0, 9999));
    assert(s.Valid() && !s.Commit(42, old));
    s.Clear();
    assert(s.Begin(42, old, {}) && s.Attach(77) && s.End(77, 1, Maximum + 1));
    assert(!s.Valid() && !s.Commit(42, old));
    s.Clear();
    assert(s.Begin(42, old, {}) && s.Attach(77));
    s.Abort();
    assert(s.Busy() && s.End(77, 1, 9999) && !s.Commit(42, old));
    s.Clear();
    assert(s.Begin(42, old, {}) && s.Attach(77) && s.End(77, 1, 0));
    assert(s.Commit(42, old) && s.Number() == 0);
    s.Abort(); assert(!s.Commit(42, old)); s.Clear(); assert(!s.Busy());
    assert(!Wire() && !Begin(42) && !CanBegin(42) && !Busy() && Step() == PollResult::Failed);
    std::puts("card dream: ok");
}
