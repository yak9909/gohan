#include "game/island_test_trip_model.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::island_test_trip;
using namespace gohan::game::island_test_trip::detail;

int main() {
    constexpr Owner owner{0x1000,0x2000,0x1234ABCD,1};
    Observation home{};
    home.live=owner; home.readable=true; home.stable=true;
    home.room=0; home.mode=6; home.closingMode=6; home.onlineSlot=4;
    home.registered=home.active=home.connected1=home.connected2=0;
    home.canSearch=home.drained=home.systemIdle=home.managerIdle=true;
    assert(Classify(owner,home)==Phase::Home);
    // 初めの駅/村内も、同じ本人・通常のフィールドなら可能。
    auto o=home; o.room=2; assert(Classify(owner,o)==Phase::Home);
    // 表示中や純正要求が残る時、別の探索を始めない。
    o=home; o.drained=false; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.joining=true; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.canSearch=false; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.managerIdle=false; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.systemIdle=false; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.registered=1; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.active=1; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.connected1=1; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.connected2=1; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.onlineSlot=1; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.stable=false; assert(Classify(owner,o)==Phase::Unavailable);
    o=home; o.readable=false; assert(Classify(owner,o)==Phase::Unavailable);
    // 読めた別本人/別管理者を拒否。遷移で一時的に消えた時は待つ。
    o=home; o.live.key=0x99999999; assert(Classify(owner,o)==Phase::OtherOwner);
    o=home; o.live.net=0x5000; assert(Classify(owner,o)==Phase::OtherOwner);
    o=home; o.live.slot=2; assert(Classify(owner,o)==Phase::OtherOwner);
    o=home; o.live.save=0x5000; assert(Classify(owner,o)==Phase::OtherOwner);
    o=home; o.live.save=0; o.live.key=0; assert(Classify(owner,o)==Phase::Unavailable);
    // 純正出航と同じ本人の島内のセーブ写し、現slotは村slotと一致しなくてもよい。
    o=home; o.mode=2; assert(Classify(owner,o)==Phase::Travelling);
    o.room=0x68; o.live.save=0x3000; o.live.slot=8;
    o.onlineSlot=1; o.mapping=4; o.connected1=o.connected2=1;
    o.systemIdle=false; o.sessionLive=true; o.onlineService=true;
    assert(Classify(owner,o)==Phase::Island);
    o.room=0x67; assert(Classify(owner,o)==Phase::Island);
    o.room=0x7F; assert(Classify(owner,o)==Phase::Island);
    // 成立印がまだ無い、通信がまだ未成立、場面遷移中なら情報を使わない。
    auto pending=o; pending.sessionLive=false; assert(Classify(owner,pending)==Phase::Travelling);
    pending=o; pending.onlineService=false; assert(Classify(owner,pending)==Phase::Travelling);
    pending=o; pending.connected2=0; assert(Classify(owner,pending)==Phase::Travelling);
    pending=o; pending.stable=false; assert(Classify(owner,pending)==Phase::Travelling);
    pending=o; pending.live.save=0; pending.live.key=0; assert(Classify(owner,pending)==Phase::Travelling);
    pending=o; pending.mapping=8; assert(Classify(owner,pending)==Phase::Travelling);
    // 通常退出中も次を開始しない。通信終了と場面復帰の両方が必要。
    pending=o; pending.leave=true; assert(Classify(owner,pending)==Phase::Returning);
    pending=o; pending.sessionLive=false; pending.systemIdle=true;
    assert(Classify(owner,pending)==Phase::Returning);
    pending=o; pending.closingMode=2; assert(Classify(owner,pending)==Phase::Returning);
    pending=home; pending.room=0x68; assert(Classify(owner,pending)==Phase::Home);
    pending=home; pending.systemIdle=false; pending.room=0;
    assert(Classify(owner,pending)==Phase::Unavailable);
    assert(Classify(owner,home)==Phase::Home);
    assert(Classify({},home)==Phase::Unavailable);
    std::puts("island test trip: owner, copied resident, native exit and drained return gates OK");
}