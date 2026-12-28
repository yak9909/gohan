#pragma once
#include "core/feature.hpp"
#include "menu/engine.hpp"
#include <span>

namespace gohan::features::island_sessions {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
// 終了通知では新しい検索・画面要求を止め、フレームを待たずに片付ける。
void StopForExit();
} // namespace gohan::features::island_sessions
