#include "game/best_friend_model.hpp"
#include <cassert>
#include <iostream>

using namespace gohan::game::best_friend::detail;
namespace {
constexpr Owner first{0x2000,0x4000,0x12345678,1};
constexpr Owner other{0x2000,0x5000,0x87654321,2};
Observation Ready(Owner owner = first) { return {owner,Service::Disconnected,true,false,false}; }
void Wait(Recovery &r, unsigned count, Observation state, bool on) {
    for (unsigned i=0;i<count;++i) assert(r.Step(state,on)==Reason::None);
}
}
int main() {
    static_assert(VillageSlot(7,2,0)==0 && VillageSlot(7,2,3)==3);
    static_assert(VillageSlot(7,6,0)==4 && VillageSlot(8,2,0)==4);
    static_assert(VillageSlot(7,2,4)==4 && VillageSlot(1,6,0)==1);
    Services q{};
    assert(Inspect(q)==Service::Disconnected);
    q[9]=8;
    assert(Inspect(q)==Service::Connected);
    for (unsigned i=0;i<9;++i) {
        q[i]=8; assert(Inspect(q)==Service::Busy);
        q[i]=0x88; assert(Inspect(q)==Service::Busy);
        q[i]=0;
    }
    q[9]=2; assert(Inspect(q)==Service::Busy);
    q[9]=10; assert(Inspect(q)==Service::Busy);

    for (unsigned service=0;service<6;++service) {
        if (service!=3) assert(ClassifyStop(service,true,true,true)==StopAction::Ignore);
        assert(ClassifyStop(service,false,true,true)==StopAction::Ignore);
    }
    assert(ClassifyStop(3,true,false,true)==StopAction::Cancel);
    assert(ClassifyStop(3,true,true,false)==StopAction::Cancel);
    assert(ClassifyStop(3,true,true,true)==StopAction::Recover);

    Recovery retry;
    retry.Arm(Reason::NetworkError,first);
    auto moved=first; moved.save+=4;
    Wait(retry,Recovery::ErrorDelay-1,Ready(moved),true);
    assert(retry.Step(Ready(moved),true)==Reason::NetworkError);
    retry.Retry(moved);
    assert(retry.Pending()==Reason::NetworkError);
    retry.Step({moved,Service::Connected,false,false,false},true);
    assert(retry.Pending()==Reason::None);
    Recovery r;
    // 初期OFF/ONを含め、しずえ退場・純正エラーの印がない場合は接続しない。
    Wait(r,100,Ready(),false);
    Wait(r,100,Ready(),true);
    r.Arm(Reason::NetworkError,first);
    Wait(r,200,Ready(),false);
    assert(r.Pending()==Reason::None);

    // 実際のしずえスキップに限り、再接続トグルOFFでも同一人物の起動補完。
    r.Arm(Reason::Startup,first);
    Wait(r,40,{first,Service::Disconnected,false,false,false},false);
    Wait(r,Recovery::StartupDelay-1,Ready(),false);
    assert(r.Step(Ready(),false)==Reason::Startup);
    Wait(r,500,Ready(),false);

    // 通信エラーの消失と、純正キューの完全な退場が両方必要。
    r.Arm(Reason::NetworkError,first);
    Wait(r,100,{first,Service::Connected,false,true,false},true);
    Wait(r,100,{first,Service::Busy,false,false,false},true);
    Wait(r,Recovery::ErrorDelay-1,Ready(),true);
    assert(r.Step(Ready(),true)==Reason::NetworkError);
    Wait(r,500,Ready(),true);

    // キューに新たな要求が入ったり画面が変わったら安定待ちをやり直す。
    r.Arm(Reason::NetworkError,first);
    Wait(r,Recovery::ErrorDelay-1,Ready(),true);
    Wait(r,1,{first,Service::Busy,false,false,false},true);
    Wait(r,Recovery::ErrorDelay-1,Ready(),true);
    assert(r.Step(Ready(),true)==Reason::NetworkError);

    // 純正の再接続が成立済みなら、追加要求なし。
    r.Arm(Reason::NetworkError,first);
    Wait(r,1,{first,Service::Connected,false,false,false},true);
    Wait(r,500,Ready(),true);
    assert(r.Pending()==Reason::None);

    // 島がservice3を借りる間は一切実行せず、明けて同一人物の場合だけ再評価。
    r.Arm(Reason::NetworkError,first);
    auto island=Ready(); island.island=true;
    Wait(r,500,island,true);
    island.service=Service::Connected;
    Wait(r,500,island,true);
    Wait(r,Recovery::ErrorDelay-1,Ready(),true);
    assert(r.Step(Ready(),true)==Reason::NetworkError);

    // 手動OFF、設定OFF→ON、別本人、期限のいずれも古い候補を復活しない。
    for (const auto reason : {Reason::Startup,Reason::NetworkError}) {
        r.Arm(reason,first); Wait(r,10,Ready(),true); r.Cancel();
        Wait(r,500,Ready(),true); assert(r.Pending()==Reason::None);
        r.Arm(reason,first); Wait(r,1,Ready(other),true);
        Wait(r,500,Ready(),true); assert(r.Pending()==Reason::None);
        r.Arm(reason,first); Wait(r,Recovery::Expiry+1,{},true);
        Wait(r,500,Ready(),true); assert(r.Pending()==Reason::None);
    }
    r.Arm(Reason::NetworkError,first); r.CancelError();
    Wait(r,500,Ready(),true);
    r.Arm(Reason::Startup,first); r.CancelError();
    Wait(r,Recovery::StartupDelay-1,Ready(),false);
    assert(r.Step(Ready(),false)==Reason::Startup);

    // 重複エラー通知で安定待ちや期限を引き延ばさない。
    r.Arm(Reason::NetworkError,first);
    for (unsigned i=0;i<Recovery::ErrorDelay-1;++i) {
        r.Arm(Reason::NetworkError,first); Wait(r,1,Ready(),true);
    }
    assert(r.Step(Ready(),true)==Reason::NetworkError);
    r.Arm(Reason::NetworkError,first);
    for (unsigned i=0;i<Recovery::Expiry+1;++i) {
        r.Arm(Reason::NetworkError,first); Wait(r,1,{},true);
    }
    assert(r.Pending()==Reason::None);
    std::cout << "best friend: startup, exact error stop, manual off, owner, island busy, debounce and expiry OK\n";
}
