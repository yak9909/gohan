#include "game/street_progress.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::street_progress {
namespace {
using namespace generated;
using Address = std::uintptr_t;
constexpr Address SaveThread=0x00956360, SaveIoOffset=0x0094B498, SaveIoSize=0x0094B49C;
constexpr Address PlayerId=0x55A6, TownId=0x55BC;
constexpr CodeCheck Checks[]{
    {vc_PLAYER_2_PPOFFSET_addr,16,0x58DEC2FD},
    {Save_EncryptValue_addr,16,0x3A95D7DB}, {Save_DecryptValue_addr,16,0xA7C3C834},
    {0x001E5708,16,0x2AEBE8F5}, {0x001E53B8,16,0x20E19C1A}, {0x003060BC,16,0xCA26699A},
    {0x003034AC,16,0x195C5574}, {0x003054D8,16,0x8FECE39D}, {0x0010B444,16,0x6CC35911},
    {0x00587C48,16,0x1111A68F}, {0x006DC614,16,0x167BEE7A}, {0x006DCAD0,16,0x834F4FAB},
    {0x00170F74,16,0x54167A85}, {0x00174FF0,16,0x13D33891}, {0x002FAF48,16,0x457790A2},
    {0x0010AF0C,16,0x0B6907F1}, {0x0024E380,16,0xC19C7592}, {0x001E4A3C,16,0xC19C7592}
};
static_assert(sizeof(AcnlEncryptedValueF010)==8);
static_assert([]{for(const auto f:Fields) if(f.offset+f.width > sizeof(AcnlGardenSavePrefix)) return false;return true;}());
bool ready=false;
template<class T> bool Load(Address a,T &out) {
    if(!memory::Readable(a,sizeof(T))) return false;
    std::memcpy(&out,reinterpret_cast<const void*>(a),sizeof(T)); return true;
}
bool IdleSave() {
    std::uint32_t thread=0,off=0,size=0;
    return Load(SaveThread,thread)&&Load(SaveIoOffset,off)&&Load(SaveIoSize,size)&&!thread&&!off&&!size;
}
bool Writable(Address a,unsigned n) {
    MemInfo info; PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&info,&page,a)) && info.state!=MEMSTATE_FREE && (info.perm&MEMPERM_READ) &&
        (info.perm&MEMPERM_WRITE) && a>=info.base_addr && a-info.base_addr<=info.size && n<=info.size-(a-info.base_addr);
}
Address At(const Snapshot &s,Field f){const auto d=Fields[unsigned(f)];return s.garden+d.offset;}
bool EncryptValue(std::uint32_t value,std::uint64_t &out) {
    alignas(8) AcnlEncryptedValueF010 tmp{};
    reinterpret_cast<Save_EncryptValue_t>(Save_EncryptValue_addr)(&tmp,value);
    const auto c=tmp.ciphertext;
    const auto check=std::uint8_t(c+(c>>8)+(c>>16)+(c>>24)+0xBAu);
    if(tmp.rotation>=26||tmp.checksum!=check||reinterpret_cast<Save_DecryptValue_t>(Save_DecryptValue_addr)(&tmp)!=value)return false;
    std::memcpy(&out,&tmp,sizeof(tmp)); return true;
}
bool CanStore(const Snapshot &s,Field f){return Writable(At(s,f),Fields[unsigned(f)].width);}
bool Store(const Snapshot &s,Field f,std::uint64_t value) {
    if(!CanStore(s,f))return false;
    std::memcpy(reinterpret_cast<void*>(At(s,f)),&value,Fields[unsigned(f)].width);return true;
}
bool ReadField(const Snapshot &s,Field f,std::uint64_t &value){
    const auto a=At(s,f);const auto n=Fields[unsigned(f)].width;
    if(!memory::Readable(a,n))return false;
    value=0;std::memcpy(&value,reinterpret_cast<const void*>(a),n);return true;
}
}
bool Wire(){return ready=VerifyNative(Checks);}
void Shutdown(){ready=false;}
bool Read(Snapshot &out) {
    out={}; if(!ready||!IdleSave())return false;
    switch_watch::Sample s;
    if(!switch_watch::Read(s)||s[switch_watch::Room]!=0||s[switch_watch::NextRoom]!=0xA5||
       s[switch_watch::Requested]!=0xFFFF||!s[switch_watch::Scene]||!s[switch_watch::Actor]||s[switch_watch::Making])return false;
    Address net=0,garden=0;
    if(!Load(g_NetGameMgrPtr_addr,net)||!memory::IsHeapPointer(net)||!memory::Readable(net+0x13268,0x46)||!clock::Offline())return false;
    const auto slot=reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if(slot>=4||!Load(g_GardenSaveBasePtr_addr,garden)||!memory::IsHeapPointer(garden))return false;
    const Address resident=garden+offsetof(AcnlGardenSavePrefix,players)+slot*sizeof(AcnlPlayerSave);
    const auto actor=reinterpret_cast<Address>(player::LocalActor());
    if(actor!=s[switch_watch::Actor]||reinterpret_cast<Address>(player::LocalSave())!=resident)return false;
    Snapshot snap; snap.garden=garden;snap.player=resident;snap.scene=s[switch_watch::Scene];snap.actor=actor;
    if(!Load(resident+PlayerId,snap.player_id)||!Load(resident+TownId,snap.town_id)||!snap.player_id||!snap.town_id)return false;
    for(unsigned i=0;i<Fields.size();++i){
        const auto a=At(snap,Field(i));const auto n=Fields[i].width;
        if(!memory::Readable(a,n))return false;
        std::memcpy(&snap.state.values[i],reinterpret_cast<const void*>(a),n);
    }
    Address again=0,currentNet=0;switch_watch::Sample current;
    if(!Load(g_GardenSaveBasePtr_addr,again)||again!=garden||!IdleSave()||!Load(g_NetGameMgrPtr_addr,currentNet)||currentNet!=net||
       !memory::Readable(currentNet+0x13268,0x46)||!clock::Offline()||reinterpret_cast<Address>(player::LocalSave())!=resident||!switch_watch::Read(current)||
       current[switch_watch::Room]!=0||current[switch_watch::NextRoom]!=0xA5||current[switch_watch::Requested]!=0xFFFF||
       current[switch_watch::Scene]!=snap.scene||current[switch_watch::Actor]!=actor||current[switch_watch::Making])return false;
    out=snap;return true;
}
Result Apply(const Snapshot &selected,Shop shop,unsigned stage,bool *restored) {
    if(restored)*restored=true;
    if(!ready)return Result::Unsupported;
    const Access access{Read,CanStore,Store,ReadField,EncryptValue};
    // ゲームのフレーム内で必要な欄だけを更新。最後に段階本体を公開する。
    return ApplyWith(selected,shop,stage,access,restored);
}
} // namespace gohan::game::street_progress
