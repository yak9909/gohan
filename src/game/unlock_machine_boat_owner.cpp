#include "game/unlock_machine_boat_owner.hpp"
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
constexpr Address SaveThread = 0x00956360;
constexpr Address SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr unsigned PersonalId = 0x55A6, TownIdOffset = 22;
constexpr Address SceneEntering = 0x0094A3C9, SceneFade = 0x0094A3CF;
constexpr unsigned NetMode = 0x13266, NetOwn = 0x13268, NetPeers = 0x1326C, NetCount = 0x1326F, NetFlag = 0x132AD;
constexpr CodeCheck Checks[] = {
    {vc_D_GARDEN_addr, 12, 0x0ECF4AFE},
    {vc_PLAYER_2_PPOFFSET_addr, 60, 0x7FF9FAC4},
    {Save_GetPlayerByOnlineSlot_addr, 148, 0x8174D179},
    {Save_GetCurrentPlayer_addr, 32, 0x1DE4E47E},
    {0x00617E74, 32, 0xEBBD7AB5}, {0x0075D804, 16, 0x358C1992}, {0x0075D798, 12, 0xB72808F7},
    {0x00605FA4, 228, 0x993BEE7A}, {0x00606350, 52, 0xF91864B2}, {0x00605BF4, 788, 0xBE7CECDB},
    {0x00126554, 20, 0xE5D0BD67}, {0x001B908C, 32, 0x06CF03FE}, {0x001B935C, 32, 0x1E768B22},
    {0x005B34A8, 32, 0xEFEC1249}, {Menu_IsIdleAndEmpty_addr, 40, 0x3D4104DA},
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
Refusal Probe(Phase phase, switch_watch::Sample &s, Address &net) {
    std::uint8_t entering = 0, fade = 0;
    if (!switch_watch::Read(s) || !Load(SceneEntering, entering) || !Load(SceneFade, fade))
        return Refusal::Unavailable;
    if (const auto why = Area(s, entering, fade); why != Refusal::None) return why;
    std::uint32_t thread = 0, offset = 0, size = 0;
    if (!Load(SaveThread, thread) || !Load(SaveIoOffset, offset) || !Load(SaveIoSize, size))
        return Refusal::Unavailable;
    if (thread || offset || size) return Refusal::Saving;
    std::uint8_t mode = 0, own = 0, peers = 0, count = 0, flag = 0;
    if (!Load(g_NetGameMgrPtr_addr, net) || !memory::IsHeapPointer(net) ||
        !Accessible(net + NetMode, NetFlag - NetMode + 1, MEMPERM_READ) ||
        !Load(net + NetMode, mode) || !Load(net + NetOwn, own) || !Load(net + NetPeers, peers) ||
        !Load(net + NetCount, count) || !Load(net + NetFlag, flag)) return Refusal::Unavailable;
    const bool idle = phase == Phase::Capture || reinterpret_cast<Menu_IsIdleAndEmpty_t>(Menu_IsIdleAndEmpty_addr)();
    return Activity(phase, false, NetOffline(mode, own, peers, flag, count), idle);
}
} // namespace
bool VerifyOwner() { return VerifyNative(Checks); }
Owner Current(Phase phase, Refusal *why) {
    const auto fail = [why](Refusal reason) -> Owner { if (why) *why = reason; return {}; };
    Owner result;
    switch_watch::Sample first{}, last{};
    if (const auto reason = Probe(phase, first, result.net); reason != Refusal::None) return fail(reason);
    if (!Load(g_GardenSaveBasePtr_addr, result.garden) || !memory::IsHeapPointer(result.garden) ||
        reinterpret_cast<Address>(reinterpret_cast<const void *(*)()>(vc_D_GARDEN_addr)()) != result.garden)
        return fail(Refusal::Person);
    result.actor = reinterpret_cast<Address>(player::LocalActor());
    result.scene = first[switch_watch::Scene];
    result.slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if (!result.actor || result.actor != first[switch_watch::Actor] || result.slot >= 4 || (first[8] & 0xFF) != result.slot)
        return fail(Refusal::Person);
    result.save = result.garden + offsetof(AcnlGardenSavePrefix, players) + result.slot * sizeof(AcnlPlayerSave);
    if (result.save != first[7] || result.save != reinterpret_cast<Address>(player::LocalSave()) ||
        result.save != reinterpret_cast<Address>(reinterpret_cast<Save_GetCurrentPlayer_t>(Save_GetCurrentPlayer_addr)()) ||
        !Load(result.save + PersonalId, result.playerId) || !Load(result.save + PersonalId + TownIdOffset, result.townId))
        return fail(Refusal::Person);
    Address garden = 0, net = 0;
    std::uint16_t playerId = 0, townId = 0;
    if (const auto reason = Probe(phase, last, net); reason != Refusal::None) return fail(reason);
    if (!result || !Load(g_GardenSaveBasePtr_addr, garden) || garden != result.garden || net != result.net ||
        last[switch_watch::Scene] != result.scene || last[switch_watch::Actor] != first[switch_watch::Actor] ||
        last[7] != result.save || (last[8] & 0xFF) != result.slot ||
        reinterpret_cast<Address>(player::LocalActor()) != result.actor ||
        reinterpret_cast<Address>(player::LocalSave()) != result.save ||
        reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4) != result.slot ||
        !Load(result.save + PersonalId, playerId) || playerId != result.playerId ||
        !Load(result.save + PersonalId + TownIdOffset, townId) || townId != result.townId) return fail(Refusal::Person);
    if (why) *why = Refusal::None;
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
