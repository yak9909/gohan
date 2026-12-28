#pragma once
#include "game/unlock_machine_boat_owner.hpp"

namespace gohan::game::unlock_boat {
using Owner = save_unlock::Owner;
// 本人のかっぺい認知と船解放だけ。クラブと運賃の状態は別。
inline constexpr unsigned KnownOffset = 0x5705, BoatOffset = 0x5712;
inline constexpr std::array<save_unlock::ByteEdit, 2> Edits(const Owner &owner) {
    return {{{owner.save + KnownOffset, 0x02, 0x02}, {owner.save + BoatOffset, 0x80, 0x80}}};
}
bool Wire();
void Shutdown();
Owner Capture();
Result Unlock(const Owner &owner);
} // namespace gohan::game::unlock_boat
