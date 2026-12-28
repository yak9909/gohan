#include "game/street_progress.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/unlock_machine_boat_owner.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::street_progress {
namespace {
using namespace generated;
using Address = std::uintptr_t;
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
bool Wire(){return ready=save_unlock::VerifyOwner() && VerifyNative(Checks);}
void Shutdown(){ready=false;}
namespace {
bool ReadAt(Snapshot &out, save_unlock::Phase phase, save_unlock::Refusal *why) {
    out={};
    if(why)*why=save_unlock::Refusal::Unavailable;
    if(!ready)return false;
    const auto owner=save_unlock::Current(phase,why);
    if(!owner)return false;
    Snapshot snap;
    snap.garden=owner.garden;snap.player=owner.save;snap.scene=owner.scene;snap.actor=owner.actor;
    snap.player_id=owner.playerId;snap.town_id=owner.townId;snap.net=owner.net;
    for(unsigned i=0;i<Fields.size();++i){
        const auto a=At(snap,Field(i));const auto n=Fields[i].width;
        if(!memory::Readable(a,n)){if(why)*why=save_unlock::Refusal::Unavailable;return false;}
        std::memcpy(&snap.state.values[i],reinterpret_cast<const void*>(a),n);
    }
    if(save_unlock::Current(phase,why)!=owner){
        if(why&&*why==save_unlock::Refusal::None)*why=save_unlock::Refusal::Person;
        return false;
    }
    out=snap;return true;
}
bool ReadCommit(Snapshot &out){return ReadAt(out,save_unlock::Phase::Commit,nullptr);}
}
bool Read(Snapshot &out,save_unlock::Refusal *why){return ReadAt(out,save_unlock::Phase::Capture,why);}
Result Apply(const Snapshot &selected,Shop shop,unsigned stage,bool *restored) {
    if(restored)*restored=true;
    if(!ready)return Result::Unsupported;
    const Access access{ReadCommit,CanStore,Store,ReadField,EncryptValue};
    // ゲームのフレーム内で必要な欄だけを更新。最後に段階本体を公開する。
    return ApplyWith(selected,shop,stage,access,restored);
}
} // namespace gohan::game::street_progress
