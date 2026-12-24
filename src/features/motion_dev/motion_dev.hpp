#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: 自分のアニメの速さと、メニューの動き。
namespace gohan::features::motion_dev {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::motion_dev
#endif
