#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: プレイヤーの切り替えを作る前に、部屋を移る間の値を記録する。
namespace gohan::features::switch_dev {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::switch_dev
#endif
