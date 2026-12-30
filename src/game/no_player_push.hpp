#pragma once
#include "game/patch_set.hpp"

namespace gohan::game::no_player_push {
Result Wire();
Result Set(bool on);
bool IsApplied();
void Shutdown();
} // namespace gohan::game::no_player_push
