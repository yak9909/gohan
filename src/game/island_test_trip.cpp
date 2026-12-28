#include "game/island_test_trip_model.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/island_join.hpp"
#include "game/island_search.hpp"
#include "game/island_session_types.hpp"
#include "core/signal.hpp"
#include <3ds.h>
#include <array>
#include <cstring>

namespace gohan::game::island_test_trip {
namespace {
using namespace detail;
using Address=std::uintptr_t;
constexpr Address Net=generated::g_NetGameMgrPtr_addr, OwnSave=0x00AA914C, Slots=0x00AA7990, Actor=0x00AA7994;
constexpr Address Scene=0x0094A3D8, RoomRequest=0x0094A3D0, NextRoom=0x0095133B;
constexpr Address Entering=0x0094A3C9, Fade=0x0094A3CF, Framework=0x00A1C0B8, Manager=0x0096EA7C;
// 純正の島からの退場命令・同期退室・通信係の初期化と、住人の写しの移動を照合する。
constexpr CodeCheck checks[]={
    {0x00516C38,172,0x8F99522A}, {0x00514134,136,0x9EAC3EAC},
    {0x0050FBC8,188,0x6D3D0817}, {0x00617364,264,0x2746C6AB},
    {0x00617F00,156,0x87231148}, {0x006181D0,452,0xA6B2194C},
    {0x0044B4BC,32,0xB848230B}, {0x00732F3C,44,0x1CE23560},
    {0x00617E74,140,0x454ED0E8}, {0x005C2D54,184,0x31BFFEF4}, {0x005C3808,148,0xD6514A55},
    {0x00518390,116,0xEB0D3B03}
};
bool checked=false;
bool LoadBytes(Address address,void *value,std::size_t bytes) {
    MemInfo info{}; PageInfo page{};
    if (address<0x100000 || address>=0x40000000 || bytes>0x40000000-address ||
        R_FAILED(svcQueryMemory(&info,&page,address)) || info.state==MEMSTATE_FREE ||
        !(info.perm&MEMPERM_READ) || address<info.base_addr ||
        address-info.base_addr>=info.size || bytes>info.size-(address-info.base_addr)) return false;
    std::memcpy(value,reinterpret_cast<const void *>(address),bytes);
    core::AcquireFence();
    return true;
}
template<class T> bool Load(Address address,T &value) { return LoadBytes(address,&value,sizeof value); }
bool Same(Address address, Address expected) {
    Address now=0;
    return Load(address,now) && now==expected;
}
bool ReadKey(Address save,std::uint32_t &key) {
    key=0;
    if (!save) return true;
    std::uint16_t player=0,town=0;
    if (!Load(save+0x55A6,player) || !Load(save+0x55A6+22,town)) return false;
    key=island_sessions::ResidentKey(player,town);
    return true;
}
bool NetRead(Observation &o) {
    std::array<std::uint8_t,0x49> field{};
    if (o.live.net && !Load(o.live.net+0x13266,field)) return false;
    if (!o.live.net) return true;
    o.mode=field[0]; o.closingMode=field[1]; o.onlineSlot=field[2];
    o.registered=field[6]; o.active=field[8];
    o.connected1=field[0x46]; o.connected2=field[0x48];
    std::uint8_t services=0;
    if (!Load(o.live.net+0x7874+9,services)) return false;
    o.onlineService=services&4;
    std::uint8_t slot=8;
    if (o.onlineSlot<4) {
        if (!Load(Slots+o.onlineSlot,slot)) return false;
        o.mapping=slot;
    }
    return true;
}
bool Layer(Observation &o, Address fw, Address mgr) {
    if (!fw) o.systemIdle=true;
    else {
        std::uint8_t fwState=0,fwBusy=0,fwEnd=0;
        if (!Load(fw+0x28,fwState) || !Load(fw+0x30,fwBusy) || !Load(fw+0x155,fwEnd)) return false;
        const bool fwIdle=(fwEnd || fwState<=2) && !fwBusy;
        Address system=0,cmd=0;
        std::uint8_t phase=0,joined=0,error=0;
        if (!Load(fw+0x1C,system) || !system ||
            !Load(system+0x2D0,phase) || !Load(system+0x77,joined) ||
            !Load(system+0x2B8,cmd) || !Load(system+0x2BC,error)) return false;
        if (cmd) {
            std::uint8_t kind=0;
            if (!Load(cmd,kind)) return false;
            o.leave=kind==12 || kind==14; // 純正通常退室/終了命令
        }
        // 終了命令は純正同期退室と層解放を終えた後でだけ状態を6へ戻す。
        o.systemIdle=fwIdle && phase==6 && !cmd && !error && !joined;
        o.sessionLive=phase==7 && joined==1 && mgr;
        if (!Same(fw+0x1C,system) || !Same(system+0x2B8,cmd)) return false;
    }
    o.managerIdle=!mgr;
    if (mgr) {
        std::uint8_t result=0,kind=0;
        Address job=0,pending=0;
        if (!Load(mgr+0x90,result) || !Load(mgr+0xA4,kind) || !Load(mgr+0x18,job)) return false;
        if (job && !Load(job+0x40,pending)) return false;
        o.managerIdle=result!=1 && kind!=5 && !pending;
    }
    return Same(Framework,fw) && Same(Manager,mgr);
}
Observation Sample() {
    Observation o;
    Address scene=0,actor=0,fw=0,mgr=0;
    std::uint8_t slot=8,room=255,next=0,entering=0,fade=0;
    std::uint16_t request=0;
    if (!Load(Net,o.live.net) || !Load(OwnSave,o.live.save) || !ReadKey(o.live.save,o.live.key) ||
        !Load(Slots,slot) || !Load(generated::g_CurrentRoomId_addr,room) ||
        !Load(Scene,scene) || !Load(Actor,actor) || !Load(RoomRequest,request) ||
        !Load(NextRoom,next) || !Load(Entering,entering) || !Load(Fade,fade) ||
        !Load(Framework,fw) || !Load(Manager,mgr) || !NetRead(o) || !Layer(o,fw,mgr)) return {};
    o.live.slot=slot; o.room=room;
    o.stable=scene && actor && request==0xFFFF && next==0xA5 && !entering && !fade;
    // 読取りでのみ観測。純正通信や場面が動いている時は次の探索を開始しない。
    if (!IslandRoom(room) && o.stable && o.mode==6 && o.closingMode==6) {
        o.drained=island_search::Drained();
        o.joining=island_join::Busy();
        o.canSearch=o.drained && !o.joining && island_search::CanStart();
    }
    std::uint8_t roomAgain=255,slotAgain=8; std::uint32_t keyAgain=0;
    if (!Same(Net,o.live.net) || !Same(OwnSave,o.live.save) || !Same(Scene,scene) ||
        !Same(Actor,actor) || !Load(Slots,slotAgain) || slotAgain!=slot ||
        !Load(generated::g_CurrentRoomId_addr,roomAgain) || roomAgain!=room ||
        !ReadKey(o.live.save,keyAgain) || keyAgain!=o.live.key ||
        !Same(Framework,fw) || !Same(Manager,mgr)) return {};
    o.readable=true;
    return o;
}
}
bool Capture(Owner &out) {
    out={};
    checked=VerifyNative(checks);
    if (!checked) return false;
    const auto o=Sample();
    if (Classify(o.live,o)!=Phase::Home) return false;
    out=o.live; return true;
}
Phase Read(const Owner &owner) {
    if (!checked || !owner.Valid()) return Phase::Unavailable;
    return Classify(owner,Sample());
}
}