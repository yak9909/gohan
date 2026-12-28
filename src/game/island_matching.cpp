#include "game/island_matching.hpp"
#include "game/island_matching_model.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/island_search.hpp"
#include "core/signal.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::island_matching {
namespace {
using namespace generated;
using namespace detail;
constexpr Address Instance=0x0094D63C;
constexpr Address Create=0x0061EF44, Destroy=0x0061F0A8, Disposer=0x00904FD4;
constexpr Address Scene=0x0094A3D8, RoomRequest=0x0094A3D0, NextRoom=0x0095133B;
constexpr unsigned Bytes=0x11AEC, Station=2;
constexpr CodeCheck Checks[]={
    {Create,32,0x0E6195FC}, {Destroy,32,0x531F1547},
    {0x0012E3AC,32,0x761C24D7}, {0x00133778,32,0xF37E1502},
    {0x0061F1AC,32,0x1469FD84},
    {sead_ExpHeap_getFreeSize_addr,32,0xE416F30F},
    {sead_ExpHeap_getMaxAllocatableSize_addr,32,0xD9151DAF},
};
core::Signal wired;
Loan loan;

bool Area(Address address, unsigned size, unsigned permissions) {
    MemInfo info{};
    PageInfo page{};
    return address && R_SUCCEEDED(svcQueryMemory(&info,&page,address)) &&
        info.state!=MEMSTATE_FREE && (info.perm&permissions)==permissions &&
        address>=info.base_addr && address-info.base_addr<info.size &&
        size<=info.size-(address-info.base_addr);
}
template<class T> T Read(Address address) {
    T value{};
    if (Area(address,sizeof(T),MEMPERM_READ)) {
        std::memcpy(&value,reinterpret_cast<const void *>(address),sizeof value);
        core::AcquireFence();
    }
    return value;
}
bool GetPair(Pair &pair) {
    if (!Area(Instance,sizeof pair,MEMPERM_READ|MEMPERM_WRITE)) return false;
    std::memcpy(&pair,reinterpret_cast<const void *>(Instance),sizeof pair);
    return true;
}
Address StageHeap() { return Read<Address>(g_ParentHeap_addr); }
bool HeapValid(Address heap) {
    return !(heap&3) && Area(heap,sizeof(SeadExpHeapPrefix),MEMPERM_READ|MEMPERM_WRITE) &&
        Read<Address>(heap)==vtbl_sead_ExpHeap_addr;
}
bool Valid(Pair pair, Address heap) {
    return pair.Complete() && !(pair.object&3) && HeapValid(heap) &&
        Area(pair.object,Bytes,MEMPERM_READ|MEMPERM_WRITE) &&
        Read<Address>(pair.object)==Disposer && Read<Address>(pair.object+4)==heap &&
        Read<Address>(Disposer)==0x0061F1AC;
}
bool Stable() {
    return Read<Address>(Scene) && Read<std::uint16_t>(RoomRequest)==0xFFFF &&
        Read<std::uint8_t>(NextRoom)==0xA5 && !Read<std::uint8_t>(0x0094A3C9) &&
        !Read<std::uint8_t>(0x0094A3CF);
}
bool AtStation() { return Read<std::uint8_t>(g_CurrentRoomId_addr)==Station; }
bool HeapRoom(Address heap) {
    if (!HeapValid(heap)) return false;
    auto *p=reinterpret_cast<SeadExpHeapPrefix *>(heap);
    // 駅の初期化と同じヒープ。確保する塊と管理領域分を先に測る。
    return reinterpret_cast<sead_ExpHeap_getFreeSize_t>(sead_ExpHeap_getFreeSize_addr)(p)>=Bytes+0x100 &&
        reinterpret_cast<sead_ExpHeap_getMaxAllocatableSize_t>(sead_ExpHeap_getMaxAllocatableSize_addr)(p,4)>=Bytes;
}
}

bool Wire() {
    wired.Set(VerifyNative(Checks));
    return wired.Get();
}
bool Available() {
    Pair pair;
    return wired.Get() && GetPair(pair) && Valid(pair,StageHeap());
}
bool Prepare() {
    Pair pair;
    if (!wired.Get() || !Stable() || !GetPair(pair)) return false;
    const auto heap=StageHeap(), scene=Read<Address>(Scene);
    const auto room=Read<std::uint8_t>(g_CurrentRoomId_addr);
    loan.Observe(pair,scene,room);
    if (Valid(pair,heap)) return true;
    if (!loan.CanCreate(pair,!AtStation()) || !island_search::Available() || !HeapRoom(heap)) return false;
    // 空き容量を測った後も、他の純正実体が現れていたら作らない。
    if (!Stable() || AtStation() || StageHeap()!=heap || Read<Address>(Scene)!=scene ||
        Read<std::uint8_t>(g_CurrentRoomId_addr)!=room || !island_search::Available() || !GetPair(pair) || !pair.Empty()) return false;
    const auto created=reinterpret_cast<Address (*)(Address)>(Create)(heap);
    if (!GetPair(pair)) return false;
    // 純正処理で実際に作成された同一実体だけを所有する。
    return loan.Record(pair,created,heap,scene,room) && Valid(pair,heap);
}
bool Release() {
    if (!loan.object) return true;
    Pair pair;
    if (!wired.Get() || !GetPair(pair)) return false;
    const auto heap=StageHeap();
    const auto action=loan.Decide(pair,heap,Read<Address>(Scene),Read<std::uint8_t>(g_CurrentRoomId_addr),
        Valid(pair,heap),Stable(),AtStation());
    if (action==Return::Done) return true;
    if (action==Return::Wait) return false;
    // 一覧actorが消えた後、純正のdisposer解除と解放を一緒に行う。
    reinterpret_cast<void (*)()>(Destroy)();
    if (!GetPair(pair)) return false;
    loan.Observe(pair);
    return !loan.object;
}
} // namespace gohan::game::island_matching
