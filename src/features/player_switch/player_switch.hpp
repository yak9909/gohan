#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 村のほかの住人に、タイトルへ戻らずに替わる。
namespace gohan::features::player_switch {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::player_switch
