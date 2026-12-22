#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: 地面のカーソルと、モデルの表示。
namespace gohan::features::world_dev {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::world_dev
#endif
