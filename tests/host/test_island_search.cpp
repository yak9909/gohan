#include "game/island_search_model.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::island_search::detail;
using gohan::game::island_sessions::Reception;
int main() {
    // 純正のサービス3だけを許す。他サービス、処理中、取消待ちを区別。
    Services services{};
    services.value[8]=8;
    assert(services.StartingFriend());
    services.value[8]=0x88;
    assert(!services.StartingFriend());
    services.value[8]=8; services.value[9]=8;
    assert(!services.StartingFriend());
    services={};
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

    // 一覧表示中の新たな検索は完了したReady/Emptyだけから開始する。
    using gohan::game::island_search::Status;
    for (auto state : {Status::Idle, Status::Connecting, Status::Searching, Status::Ready,
                       Status::Empty, Status::Error, Status::Cancelled}) {
        assert(ListState(state) == (state==Status::Searching || state==Status::Ready || state==Status::Empty));
        assert(CanRefresh(state,true,false,false) == (state==Status::Ready || state==Status::Empty));
        assert(!CanRefresh(state,false,false,false));
        assert(!CanRefresh(state,true,true,false));
        assert(!CanRefresh(state,true,false,true));
        assert(NativeDrained(state,false,false)==(state!=Status::Connecting && state!=Status::Searching));
        assert(!NativeDrained(state,true,false));
        assert(!NativeDrained(state,false,true));
    }
    Exchange e;
    assert(!e.Pending() && !e.Claim());
    assert(e.Request() && e.Pending() && !e.Request());
    e.Cancel(); // ネット側にまだ届かない取消は即終了
    assert(!e.Claim() && !e.Pending() && e.State() == Phase::Failed);
    assert(e.Request() && e.Claim() && !e.Claim() && !e.Request());
    e.Cancel();
    assert(e.Pending() && e.Cancelled() && !e.Request());
    // UIの排出期限に関係なく、nativeの完了が返るまでは通信の再利用不可。
    assert(!NativeDrained(Status::Cancelled,e.Pending(),false));
    e.Finish(true, many); // 遅れて到着しても表示しない
    assert(e.State() == Phase::Failed && !e.Pending());
    assert(NativeDrained(Status::Cancelled,e.Pending(),false));
    assert(!NativeDrained(Status::Cancelled,e.Pending(),true));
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
    // 更新で空になる場合も成功。旧結果を使う状態(Ready)ではない間は二重要求しない。
    assert(e.Request() && e.State()==Phase::Requested && !e.Request());
    assert(e.Claim() && e.State()==Phase::Running && !e.Request());
    e.Finish(true,empty);
    assert(e.State()==Phase::Ready && e.Value().count==0);
    assert(e.Request() && e.Claim());
    e.Stop();
    e.Finish(true, many);
    assert(e.Stopped() && e.Cancelled() && e.State() == Phase::Failed && !e.Request());
    std::puts("island search: capacity/record filtering/retry/cancel/stale/exit OK");
}
