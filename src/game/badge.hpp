#pragma once
#include "game/patch_set.hpp"

namespace gohan::game::badge {
Result Wire();
Result Set(bool on);
bool IsApplied();
void Shutdown();
} // namespace gohan::game::badge
