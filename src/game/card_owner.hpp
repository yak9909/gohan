#pragma once
#include <cstdint>
#include <cstddef>
#ifdef __arm__
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#endif

namespace gohan::game::card::owner_check {
using Address = std::uintptr_t;
constexpr Address Cache = 0x00A7E790;
constexpr bool Matches(Address owner, unsigned slot, Address first, unsigned stride) {
    if (!owner || slot >= 8 || !stride) return false;
    if (slot < 4) return first && owner == first + stride * slot;
    return owner == Cache + stride * (slot - 4);
}
#ifdef __arm__
inline Address Local() {
    using namespace generated;
    const auto save = reinterpret_cast<Address>(reinterpret_cast<Save_GetCurrentPlayer_t>(Save_GetCurrentPlayer_addr)());
    if (!save || !memory::Readable(save, sizeof(AcnlPlayerSave))) return 0;
    const auto mapped = reinterpret_cast<Address>(reinterpret_cast<Save_GetPlayerByOnlineSlot_t>(Save_GetPlayerByOnlineSlot_addr)(4));
    return mapped == save ? save : 0;
}
inline bool Cached(Address owner) {
    return owner >= Cache && owner < Cache + 4 * sizeof(generated::AcnlPlayerSave);
}
inline bool Owns(Address owner, Address garden) {
    using namespace generated;
    if (!owner || !memory::IsHeapPointer(garden) || Local()!=owner) return false;
    const auto slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    return Matches(owner,slot,garden+offsetof(AcnlGardenSavePrefix,players),sizeof(AcnlPlayerSave));
}
#endif
}
