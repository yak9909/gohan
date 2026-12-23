#pragma once
#include "game/patch_set.hpp"

// 屋外で、持ち物のどのアイテムも、自分の足元へ引いて・「じめんにおく」で置けるようにする。
namespace gohan::game::ground_place {
bool Wire();
Result Set(bool on);
bool IsActive();
void Shutdown();
} // namespace gohan::game::ground_place
