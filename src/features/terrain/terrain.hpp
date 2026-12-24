#pragma once
#ifdef GOHAN_DEV
#include "core/feature.hpp"
#include "menu/binding.hpp"
#include <span>

// 開発用: 村の区画を 1 つ替える・前の地形に戻す（地形エディターの段 1。画面なし）。
namespace gohan::features::terrain {
const core::Feature &Feature();
std::span<const menu::Bound> Bindings();
} // namespace gohan::features::terrain
#endif
