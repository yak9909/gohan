#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: 屋外の丸みと画角。
namespace gohan::features::view_dev {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::view_dev
#endif
