#include "game/island_search_model.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::island_search::detail;
using gohan::game::island_sessions::Reception;
int main() {
    // 純正のサービス3だけを許す。他サービス、処理中、取消待ちを区別。
    Services services{};
    assert(services.Disconnected() && !services.Requested());
    services.value[0]=8; assert(services.Requested() && !services.Connected() && services.OnlyFriend());
    services.value[0]=0; services.value[8]=8;
    assert(services.Requested() && !services.Connected());
    services.value[8]=0; services.value[9]=8;
    assert(services.Connected() && services.Requested());
    services.value[0]=0x88;
    assert(!services.Requested() && !services.Connected() && services.OnlyFriend());
    services.value[1]=2; assert(!services.OnlyFriend() && !services.Quiet());
    services.value[0]=services.value[1]=0; services.value[9]=10;
    assert(!services.OnlyFriend() && !services.Connected());
    assert(!ListLimit(0) && ListLimit(1) && !ListLimit(2) && ListLimit(18) && !ListLimit(19));
    Snapshot single;
    single.capacity = 1;
    assert(!single.Add({3001, 1, 1, 1, 4, 1}, 3002));
    assert(!single.Add({3002, 1, 0, 1, 4, 1}, 3002));
    assert(!single.Add({3002, 1, 5, 1, 4, 1}, 3002));
    assert(!single.Add({3002, 1, 2, 1, 1, 1}, 3002));
    assert(!single.Add({3002, 1, 2, 2, 1, 1}, 3002));
    assert(!single.Add({3002, 1, 2, 0, 4, 1}, 3002));
    assert(!single.Add({3002, 1, 2, 1, 5, 1}, 3002));
    assert(!single.Add({3002, 0, 2, 1, 4, 1}, 3002));
    assert(single.Add({3002, 0x12345678, 2, 1, 4, 1}, 3002));
    assert(single.rows[0].id == 0x12345678 && single.rows[0].players == 2 &&
        single.rows[0].capacity == 4 && single.rows[0].reception == Reception::Open);
    assert(!single.Add({3002, 7, 2, 1, 4, 1}, 3002));
    Snapshot many;
    many.capacity = 18;
    assert(!many.Add({3002, 2, 1, 1, 4, 1}, 33));
    assert(many.Add({33, 1, 3, 1, 3, 0}, 33));
    assert(many.rows[0].capacity == 3 && many.rows[0].reception == Reception::Closed);
    assert(!many.Add({33, 1, 2, 1, 4, 1}, 33));
    assert(many.Add({33, 2, 2, 1, 3, 2}, 33));
    assert(many.rows[1].reception == Reception::Unknown);
    for (unsigned i = 3; i <= 18; ++i) assert(many.Add({33, i, 1, 1, 4, 1}, 33));
    assert(many.count == 18 && !many.Add({33, 19, 2, 1, 4, 1}, 33));

    Exchange e;
    assert(!e.Pending() && !e.Claim());
    assert(e.Request() && e.Pending() && !e.Request());
    e.Cancel(); // ネット側にまだ届かない取消は即終了
    assert(!e.Claim() && !e.Pending() && e.State() == Phase::Failed);
    assert(e.Request() && e.Claim() && !e.Claim() && !e.Request());
    e.Cancel();
    assert(e.Pending() && e.Cancelled() && !e.Request());
    e.Finish(true, many); // 遅れて到着しても表示しない
    assert(e.State() == Phase::Failed && !e.Pending());
    assert(e.Request() && e.Claim() && !e.Cancelled());
    e.Finish(false);
    assert(e.State() == Phase::Failed);
    assert(e.Request() && e.Claim());
    Snapshot empty;
    empty.capacity = 18;
    e.Finish(true, empty);
    assert(e.State() == Phase::Ready && e.Value().count == 0 && e.Value().capacity == 18);
    assert(e.Request() && e.Claim());
    e.Finish(true, single);
    assert(e.State() == Phase::Ready && e.Value().count == 1 && e.Value().rows[0].id == 0x12345678);
    assert(e.Request() && e.Claim());
    e.Stop();
    e.Finish(true, many);
    assert(e.Stopped() && e.Cancelled() && e.State() == Phase::Failed && !e.Request());
    std::puts("island search: capacity/record filtering/retry/cancel/stale/exit OK");
}
