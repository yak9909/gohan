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
    assert(!s.Commit(42, old, true)); // 終了要求が確定通知より後でも未保存なら反映しない。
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
    const ShutdownImage pending{true, true, false, 2, 54, 0, -1};
    assert(CancelQueued(false, pending) && !CancelQueued(true, pending));
    auto image = pending; image.sameContext = false; assert(!CancelQueued(false, image));
    image = pending; image.empty = false; assert(!CancelQueued(false, image));
    image = pending; image.state = 3; assert(!CancelQueued(false, image));
    image = pending; image.menu = 49; assert(!CancelQueued(false, image));
    image = pending; image.arg = 1; assert(!CancelQueued(false, image));
    image = pending; image.title = 1; assert(!CancelQueued(false, image));
    const ShutdownImage ownOut{true, false, true, 1, 54, 0, -1};
    assert(CancelOwnOut(false, ownOut, true, 1) && CancelOwnOut(false, ownOut, true, 0));
    assert(!CancelOwnOut(true, ownOut, true, 1) && !CancelOwnOut(false, ownOut, false, 1));
    image = ownOut; image.ownScreen = false; assert(!CancelOwnOut(false, image, true, 1));
    image = ownOut; image.sameContext = false; assert(!CancelOwnOut(false, image, true, 1));
    assert(!CancelOwnOut(false, ownOut, true, 2));
    assert(RestoreOutNumber(1, 1234, 1234, 2, 2));
    assert(!RestoreOutNumber(0, 1234, 1234, 2, 2) && !RestoreOutNumber(1, 1234, 4321, 2, 2));
    assert(!RestoreOutNumber(1, 1234, 1234, 1, 2));
    assert(!RestoreOutNumber(1, Maximum + 1, Maximum + 1, 2, 2));
    const ShutdownImage done{true, true, false, 1, 54, 0, -1};
    assert(RestorePublished(true, done, 1234, 1, 1234, 1));
    assert(RestorePublished(true, ownOut, 1234, 1, 1234, 1));
    assert(!RestorePublished(false, done, 1234, 1, 1234, 1));
    assert(!RestorePublished(true, done, 1234, 0, 1234, 1));
    image = done; image.sameContext = false; assert(!RestorePublished(true, image, 1234, 1, 1234, 1));
    image = done; image.state = 2; assert(!RestorePublished(true, image, 1234, 1, 1234, 1));
    image = done; image.menu = 49; assert(!RestorePublished(true, image, 1234, 1, 1234, 1));
    image = done; image.arg = 1; assert(!RestorePublished(true, image, 1234, 1, 1234, 1));
    image = done; image.title = 1; assert(!RestorePublished(true, image, 1234, 1, 1234, 1));
    image = done; image.empty = false; assert(!RestorePublished(true, image, 1234, 1, 1234, 1));
    RequestShutdown(); Shutdown(); Shutdown();
    assert(!Wire() && !Begin(42) && !CanBegin(42) && !Busy() && Step() == PollResult::Failed);
    std::puts("card dream: ok");
}
