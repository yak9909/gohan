#include "game/island_join_model.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::island_join;
using namespace gohan::game::island_join::detail;
using gohan::game::island_sessions::Reception;

int main() {
    const Session chosen{0x101,2,4,Reception::Open};
    const Session other{0x202,1,4,Reception::Open};
    const Session full{0x101,4,4,Reception::Open};
    const Session closed{0x101,1,4,Reception::Closed};
    const Session unknown{0x101,1,4,Reception::Unknown};
    const Session rows[]{other,chosen};
    const Session dup[]{chosen,chosen};
    const Session stale[]{other,full};
    assert(FindExact(rows,chosen.id) && FindExact(rows,other.id));
    assert(!FindExact(rows,0) && !FindExact(rows,3));
    assert(!FindExact(dup,chosen.id) && !FindExact(stale,chosen.id));
    assert(!FindExact({&closed,1},chosen.id) && !FindExact({&unknown,1},chosen.id));
    assert(!FindExact({},chosen.id));
    using gohan::game::island_sessions::ResidentKey;
    assert(!ResidentKey(0,4) && !ResidentKey(3,0));
    assert(ResidentKey(3,4)==0x00040003 && ResidentKey(3,4)!=ResidentKey(3,5) && ResidentKey(3,4)!=ResidentKey(2,4));
    unsigned absent=0;
    assert(TravellingOwner(true,true,false,1,1,false,absent));
    for (unsigned i=0;i<180;++i) assert(TravellingOwner(true,false,true,4,1,true,absent));
    assert(!TravellingOwner(true,false,true,4,1,true,absent));
    assert(TravellingOwner(true,true,false,1,1,false,absent) && absent==0);
    assert(!TravellingOwner(true,false,false,1,1,true,absent)); // 別人の保存
    assert(!TravellingOwner(true,false,true,2,1,true,absent)); // 別の住人
    assert(!TravellingOwner(true,false,true,4,1,false,absent)); // 通常場面では欠損拒否
    assert(!TravellingOwner(false,true,false,1,1,true,absent));
    Gate gate;
    assert(gate.Claim(true) == Route::Stock && !gate.Busy());
    assert(gate.Begin() && !gate.Begin() && !gate.Commit());
    assert(gate.Claim(true) == Route::Stock && Public(gate.State()) == Status::Validating);
    gate.ValidationFailed(true);
    assert(!gate.Busy() && Public(gate.State()) == Status::Unavailable);
    assert(gate.Begin() && gate.Arm());
    assert(gate.Busy() && Public(gate.State()) == Status::Armed && !gate.Begin());
    gate.Cancel(true); // 出航直前の取消でも、同じ出航は純正ランダムへ流さない。
    assert(gate.Claim(true) == Route::Reject && gate.Busy() && !gate.Begin());
    gate.Retire();
    assert(!gate.Busy() && gate.Claim(true) == Route::Stock);
    assert(gate.Begin() && gate.Arm());
    gate.Departing();
    assert(gate.Claim(false) == Route::Reject);
    assert(gate.Claim(true) == Route::Reject && !gate.Commit());
    gate.Retire();
    assert(gate.Begin() && gate.Arm());
    assert(gate.Claim(true) == Route::Target && gate.Claim(true) == Route::Reject);
    gate.Cancel(true);
    assert(!gate.Commit() && gate.State() == Phase::Rejecting);
    gate.Retire();
    assert(gate.Begin() && gate.Arm() && gate.Claim(true) == Route::Target);
    gate.CheckedFailure(); // 再検索で満員・閉鎖・消滅・条件不一致。
    assert(!gate.Commit() && gate.Claim(true) == Route::Reject);
    gate.Retire();
    assert(gate.Begin() && gate.Arm() && gate.Claim(true) == Route::Target && gate.Commit());
    assert(!gate.Commit() && gate.Claim(true) == Route::Reject);
    gate.Joined(false); // 通信の拒否から別IDへ行かない。
    assert(gate.Busy() && gate.Claim(true) == Route::Reject);
    gate.Retire();
    assert(gate.Begin() && gate.Arm() && gate.Claim(true) == Route::Target && gate.Commit());
    gate.Cancel(true); // 固定ID通信をゲームに渡した後は純正の取消に任せる。
    gate.Joined(true);
    assert(gate.Busy() && Public(gate.State()) == Status::Started && gate.Claim(true) == Route::Reject);
    gate.Retire();
    assert(!gate.Busy() && Public(gate.State()) == Status::Started);
    // 接続が維持されていても更新中・取消済みなどを新規予約に使わない。
    using SearchStatus = gohan::game::island_search::Status;
    for (auto state: {SearchStatus::Idle,SearchStatus::Connecting,SearchStatus::Searching,
                      SearchStatus::Error,SearchStatus::Cancelled}) {
        assert(!CanReserveNew(state,true,true));
    }
    for (auto state: {SearchStatus::Ready,SearchStatus::Empty}) {
        assert(CanReserveNew(state,true,true));
        assert(!CanReserveNew(state,false,true));
        assert(!CanReserveNew(state,true,false));
        assert(!CanReserveNew(state,false,false));
    }
    // 新規の明示予約: 一覧に既存IDがなくても、純正の作成経路だけ一度選ぶ。
    assert(gate.Claim(true,Intent::New)==Route::Stock);
    assert(gate.Begin() && gate.Arm());
    gate.Departing();
    assert(gate.Claim(true,Intent::New)==Route::Create);
    assert(gate.Claim(true,Intent::New)==Route::Reject);
    assert(gate.Commit() && !gate.Commit());
    gate.Joined(true);
    assert(gate.State()==Phase::Accepted && gate.Claim(true,Intent::New)==Route::Reject);
    gate.Retire();
    assert(!gate.Busy() && gate.Claim(true,Intent::New)==Route::Stock);
    assert(gate.Begin() && gate.Arm() && gate.Claim(true,Intent::New)==Route::Create);
    gate.Cancel(true);
    assert(!gate.Commit() && gate.Claim(true,Intent::New)==Route::Reject);
    gate.Retire();
    assert(gate.Begin() && gate.Arm() && gate.Claim(false,Intent::New)==Route::Reject);
    assert(gate.Claim(true,Intent::New)==Route::Reject);
    gate.Retire();
    assert(gate.Begin() && gate.Arm() && gate.Claim(true,Intent::New)==Route::Create && gate.Commit());
    gate.Joined(false); // 新規作成失敗を自動マッチに戻さない。
    assert(gate.Claim(true,Intent::New)==Route::Reject);
    gate.Retire();
    assert(gate.Begin() && gate.Arm() && gate.Claim(true) == Route::Target);
    gate.Stop();
    assert(!gate.Commit() && gate.Claim(true) == Route::Reject);
    gate.CheckedFailure(); gate.Retire();
    assert(!gate.Begin() && !gate.Arm() && !gate.Busy());
    std::puts("island join: exact ID, explicit create, full/closed/missing, cancel, claim, commit, duplicate and exit OK");
}