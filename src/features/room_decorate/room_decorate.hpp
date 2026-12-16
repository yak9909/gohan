#pragma once
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 模様替えに足す部品（家具リストとゴミ箱）。
namespace gohan::features::room_decorate {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::room_decorate
