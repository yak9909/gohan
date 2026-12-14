#pragma once
#include "core/feature.hpp"
#include "game/map_clones.hpp"
#include <span>

// マップエディターの移動の複製（持ち主は 1 つ）。出している間だけ毎フレームの処理に入り、
// 出すのをやめたら数フレーム後に体とヒープを返してから抜ける。
namespace gohan::world::MapClones {
// 毎フレーム、出したい物（最大 game::map_clones::MaxClones）。空なら Hide と同じ。
bool Show(const void *owner, std::span<const game::map_clones::Clone>);
void Hide(const void *owner);
const core::Feature &Feature();
} // namespace gohan::world::MapClones
