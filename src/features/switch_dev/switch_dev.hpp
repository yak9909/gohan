#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: プレイヤーの切り替えと、部屋を移る間の値の記録。
namespace gohan::features::switch_dev {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::switch_dev
#endif
