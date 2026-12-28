#include "game/unlock_machine_boat_owner.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::save_unlock {
namespace {
using namespace generated;
constexpr Address SaveBusy = 0x006070CC, SaveThread = 0x00956360;
constexpr Address SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr unsigned PersonalId = 0x55A6, TownIdOffset = 22;
constexpr unsigned NetMode = 0x13266, NetLast = 0x132AD;
constexpr CodeCheck Checks[] = {
    {vc_D_GARDEN_addr, 12, 0x0ECF4AFE},
    {vc_PLAYER_2_PPOFFSET_addr, 60, 0x7FF9FAC4},
    {Save_GetPlayerByOnlineSlot_addr, 148, 0x8174D179},
    {Save_GetCurrentPlayer_addr, 32, 0x1DE4E47E},
    {SaveBusy, 64, 0x76D518D0}, {0x00617E74, 32, 0xEBBD7AB5},
};
bool Accessible(Address address, std::size_t size, unsigned permissions) {
    MemInfo area; PageInfo page;
    return address && R_SUCCEEDED(svcQueryMemory(&area, &page, address)) &&
        area.state != MEMSTATE_FREE && (area.perm & permissions) == permissions &&
        address >= area.base_addr && address - area.base_addr <= area.size &&
        size <= area.size - (address - area.base_addr);
}
template<class T> bool Load(Address address, T &out) {
    if (!Accessible(address, sizeof(T), MEMPERM_READ)) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(T));
    return true;
}
bool IdleSave() {
    std::uint32_t thread = 0, offset = 0, size = 0;
    return Load(SaveThread, thread) && Load(SaveIoOffset, offset) && Load(SaveIoSize, size) &&
        !thread && !offset && !size && !reinterpret_cast<int (*)()>(SaveBusy)();
}
bool Stable(const switch_watch::Sample &s) {
    return s[switch_watch::Room] == 0 && s[switch_watch::NextRoom] == 0xA5 &&
        s[switch_watch::Requested] == 0xFFFF && s[switch_watch::Scene] && s[switch_watch::Actor] &&
        !s[switch_watch::Making] && !s[switch_watch::FirstBackup] &&
        !s[switch_watch::FirstBackup + 1] && !s[switch_watch::FirstBackup + 2];
}
bool Offline(Address net) {
    std::uint8_t mode = 0;
    return memory::IsHeapPointer(net) && Accessible(net + NetMode, NetLast - NetMode + 1, MEMPERM_READ) &&
        Load(net + NetMode, mode) && mode == 6 && clock::Offline() && clock::MenuIdle();
}
} // namespace
bool VerifyOwner() { return VerifyNative(Checks); }
Owner Current() {
    Owner result;
    switch_watch::Sample first{}, last{};
    if (!IdleSave() || !switch_watch::Read(first) || !Stable(first) ||
        !Load(g_NetGameMgrPtr_addr, result.net) || !Offline(result.net) ||
        !Load(g_GardenSaveBasePtr_addr, result.garden) || !memory::IsHeapPointer(result.garden) ||
        reinterpret_cast<Address>(reinterpret_cast<const void *(*)()>(vc_D_GARDEN_addr)()) != result.garden) return {};
    result.actor = reinterpret_cast<Address>(player::LocalActor());
    result.scene = first[switch_watch::Scene];
    result.slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if (!result.actor || result.actor != first[switch_watch::Actor] || result.slot >= 4 || (first[8] & 0xFF) != result.slot) return {};
    result.save = result.garden + offsetof(AcnlGardenSavePrefix, players) + result.slot * sizeof(AcnlPlayerSave);
    if (result.save != first[7] || result.save != reinterpret_cast<Address>(player::LocalSave()) ||
        result.save != reinterpret_cast<Address>(reinterpret_cast<Save_GetCurrentPlayer_t>(Save_GetCurrentPlayer_addr)()) ||
        !Load(result.save + PersonalId, result.playerId) || !Load(result.save + PersonalId + TownIdOffset, result.townId)) return {};
    Address garden = 0, net = 0;
    std::uint16_t playerId = 0, townId = 0;
    if (!result || !Load(g_GardenSaveBasePtr_addr, garden) || garden != result.garden ||
        !Load(g_NetGameMgrPtr_addr, net) || net != result.net || !Offline(net) ||
        !IdleSave() || !switch_watch::Read(last) || !Stable(last) ||
        last[switch_watch::Scene] != result.scene || last[switch_watch::Actor] != first[switch_watch::Actor] ||
        last[7] != result.save || (last[8] & 0xFF) != result.slot ||
        reinterpret_cast<Address>(player::LocalActor()) != result.actor ||
        reinterpret_cast<Address>(player::LocalSave()) != result.save ||
        reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4) != result.slot ||
        !Load(result.save + PersonalId, playerId) || playerId != result.playerId ||
        !Load(result.save + PersonalId + TownIdOffset, townId) || townId != result.townId) return {};
    return result;
}
bool NativeMemory::Writable(Address address) const { return Accessible(address, 1, MEMPERM_READ | MEMPERM_WRITE); }
bool NativeMemory::Read(Address address, std::uint8_t &out) const { return Load(address, out); }
bool NativeMemory::Write(Address address, std::uint8_t value) const {
    if (!Writable(address)) return false;
    std::memcpy(reinterpret_cast<void *>(address), &value, sizeof(value));
    __dmb();
    return true;
}
} // namespace gohan::game::save_unlock
