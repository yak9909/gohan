#pragma once
#include "game/unlock_machine_boat_owner.hpp"

namespace gohan::game::unlock_machine {
using Owner = save_unlock::Owner;
// あさみへの会話回数は純正の4ビット欄。値10で解放する。
inline constexpr unsigned CountOffset = 0x5710, GreetingOffset = 0x5711, MachineOffset = 0x621D5;
inline constexpr std::array<save_unlock::ByteEdit, 3> Edits(const Owner &owner) {
    return {{{owner.save + CountOffset, 0x78, 0x50},
             {owner.save + GreetingOffset, 0x01, 0x01},
             {owner.garden + MachineOffset, 0x80, 0x80}}};
}
bool Wire();
void Shutdown();
Owner Capture();
Result Unlock(const Owner &owner);
} // namespace gohan::game::unlock_machine
