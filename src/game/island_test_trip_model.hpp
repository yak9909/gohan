#pragma once
#include "game/island_test_trip.hpp"

namespace gohan::game::island_test_trip::detail {
struct Observation {
    Owner live{};
    unsigned room=255, mode=255, closingMode=255, onlineSlot=4, mapping=8;
    unsigned registered=255, active=255, connected1=255, connected2=255;
    bool readable=false, stable=false, systemIdle=false, sessionLive=false, leave=false;
    bool managerIdle=false, canSearch=false, drained=false, joining=false, onlineService=false;
};
constexpr bool IslandRoom(unsigned room) { return 0x68<=room && room<=0x7F; }
constexpr Phase Classify(const Owner &owner, const Observation &o) {
    if (!owner.Valid() || !o.readable) return Phase::Unavailable;
    if (o.live.net && o.live.net!=owner.net) return Phase::OtherOwner;
    // 島への遷移で本人の写しが変わる。一時的に値がない時は他人と断定しない。
    if (o.stable && o.live.key && o.live.key!=owner.key) return Phase::OtherOwner;
    if (o.leave) return Phase::Returning;
    if (IslandRoom(o.room)) {
        if (o.stable && o.live.save && o.live.key==owner.key && o.mode==2 && o.closingMode==6 &&
            o.sessionLive && o.onlineService && o.connected1 && o.connected2 && o.onlineSlot<4 && o.mapping<8)
            return Phase::Island;
        return o.mode==6 || o.closingMode!=6 || o.systemIdle ? Phase::Returning : Phase::Travelling;
    }
    if (o.mode==2) return o.closingMode!=6 ? Phase::Returning : Phase::Travelling;
    if (!o.stable || !o.live.save || !o.live.key || !o.live.net) return Phase::Unavailable;
    if (o.mode!=6 || o.closingMode!=6) return Phase::Unavailable;
    // 正常帰還後、元の本人のセーブと村の枠、純正通信の初期状態を再確認する。
    if (o.live.slot<4 && (o.live.slot!=owner.slot || o.live.save!=owner.save))
        return Phase::OtherOwner;
    if (o.live.slot!=owner.slot || o.live.save!=owner.save || o.live.key!=owner.key ||
        !o.systemIdle || !o.managerIdle || o.onlineSlot!=4 || o.registered || o.active ||
        o.connected1 || o.connected2 || o.onlineService || !o.canSearch || !o.drained || o.joining)
        return Phase::Unavailable;
    return Phase::Home;
}
}